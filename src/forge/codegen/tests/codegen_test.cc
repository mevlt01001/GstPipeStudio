// codegen_test.cc – forge.codegen: what a definition becomes, and that a
// changed one leaves the author's code alone. That the text compiles and runs
// is tested on gps-element.
// SPDX-License-Identifier: MIT
#include "forge/codegen/codegen.h"

#include <cstddef>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "forge/parts/parts.h"
#include "forge/spec/spec.h"
#include "testing/check.h"

using gps::forge::Caps;
using gps::forge::Coordination;
using gps::forge::Direction;
using gps::forge::Files;
using gps::forge::Generate;
using gps::forge::Input;
using gps::forge::Mutability;
using gps::forge::Overflow;
using gps::forge::Port;
using gps::forge::Presence;
using gps::forge::Property;
using gps::forge::PropertyType;
using gps::forge::Regenerate;
using gps::forge::Spec;
using gps::testing::Contains;

namespace {

Port port(const std::string& name, Direction direction,
          Caps caps = Caps::kVideoRaw) {
  Port p;
  p.name = name;
  p.direction = direction;
  p.caps = caps;
  return p;
}

Spec spec(std::vector<Port> ports) {
  Spec s;
  s.id = "my_el";
  s.long_name = "My element";
  s.ports = std::move(ports);
  return s;
}

Property property(const std::string& name, PropertyType type,
                  const std::string& value = "", const std::string& min = "",
                  const std::string& max = "") {
  Property p;
  p.name = name;
  p.type = type;
  p.default_value = value;
  p.min = min;
  p.max = max;
  return p;
}

std::string Replaced(std::string text, const std::string& what,
                     const std::string& with) {
  for (size_t at = 0; (at = text.find(what, at)) != std::string::npos;
       at += with.size()) {
    text.replace(at, what.size(), with);
  }
  return text;
}

std::string WhyNot(const Spec& s, const Files& now) {
  auto r = Regenerate(s, now);
  return std::holds_alternative<std::string>(r) ? std::get<std::string>(r) : "";
}

}  // namespace

int main() {
  const Port sink = port("sink", Direction::kSink),
             src = port("src", Direction::kSrc);
  const Port asink = port("sink", Direction::kSink, Caps::kAudioRaw),
             asrc = port("src", Direction::kSrc, Caps::kAudioRaw);
  {  // the base class follows the kind
    Port in = port("in", Direction::kSink);
    const std::pair<Spec, const char*> cases[]{
        {spec({sink, src}), "VideoFilterElement"},
        {spec({asink, asrc}), "AudioFilterElement"},
        {spec({sink, asrc}), "TransformElement"},
        {spec({src}), "SourceElement"},
        {spec({sink}), "SinkElement"},
        {spec({in, src}), "Element"}};
    for (const auto& [s, base] : cases) {
      const Files f = Generate(s);
      GPS_CHECK(Contains(
          f.source,
          std::string("class CustomElement final : public ") + base + " {"));
      GPS_CHECK(Contains(f.source, "GPS_ELEM_DEFINE_PLUGIN(my_el,") &&
                Contains(f.source,
                         "registerElement<CustomElement>(plugin, \"my_el\")"));
      GPS_CHECK(
          Contains(f.cmake, "add_library(custom_plugin MODULE my_el.cpp)") &&
          Contains(f.cmake, "OUTPUT_NAME gstmy_el "));
      auto again = Regenerate(s, f);  // the same definition changes nothing
      GPS_CHECK(std::holds_alternative<Files>(again) &&
                std::get<Files>(again).source == f.source &&
                std::get<Files>(again).cmake == f.cmake);
    }
  }
  {  // values as C++
    Spec s = spec({sink, src});
    s.long_name =
        "\"Ğ\\\"1";  // quotes, a backslash, two bytes and a digit after them
    s.properties = {
        property("a-b", PropertyType::kInt, "5", "-2147483648", "7"),
        property("u", PropertyType::kUInt64, "18446744073709551615"),
        property("l", PropertyType::kInt64, "-9223372036854775808"),
        property("f", PropertyType::kFloat, "0.1", "0", "1e10"),
        property("d", PropertyType::kDouble, "0.1"),
        property("t", PropertyType::kBool, "1"),
        property("s", PropertyType::kString, "x\ny")};
    s.properties[0].mutability = Mutability::kReady,
    s.properties[0].controllable = true;
    const std::string text = Generate(s).source;
    for (const char* part :
         {R"("\"\304\236\\\"1")",
          "b.properties.prop(\"a-b\", &CustomElement::prop_a_b_, int32_t{5LL}, "
          "std::numeric_limits<int32_t>::min(), int32_t{7LL})",
          ".mutability(Mutability::Ready).controllable(true);",
          "    int32_t prop_a_b_ = int32_t{5LL};",
          "uint64_t{18446744073709551615ULL}, uint64_t{0ULL}, "
          "uint64_t{18446744073709551615ULL}",
          "std::numeric_limits<int64_t>::min(), "
          "std::numeric_limits<int64_t>::min(), int64_t{9223372036854775807LL}",
          "static_cast<float>(0.100000001), static_cast<float>(0), "
          "static_cast<float>(1e+10)",
          "static_cast<double>(0.10000000000000001)",
          "    bool prop_t_ = true;",
          "    std::string prop_s_ = std::string(\"x\\012y\");"}) {
      GPS_CHECK(Contains(text, part));
    }
  }
  {  // ports, coordination and dependencies
    Port a = port("a", Direction::kSink), b = port("b", Direction::kSink);
    a.input = b.input = Input::kBoundedQueue;
    b.queue_capacity = 2, b.overflow = Overflow::kDropOldest;
    Port request = port("src_%u", Direction::kSrc),
         late = port("late", Direction::kSrc);
    request.presence = Presence::kRequest, late.presence = Presence::kSometimes;
    Port box = port("box", Direction::kSink, Caps::kCustomMime);
    box.caps_detail = "application/x-float", box.input = Input::kMailbox,
    box.mailbox_default = "0.5";
    Spec s = spec({a, b, request, late, box});
    s.extra_pkg_config = {"one", "two"};
    s.extra_find_packages = {"OpenCV"};
    std::string text = Generate(s).source;
    for (const char* part :
         {"b.addSinkPort(\"b\", readCaps(\"video/x-raw\"), Presence::Always, "
          "InputMode::BoundedQueue, 2, OverflowPolicy::DropOldest);",
          "b.addSrcPort(\"src_%u\", readCaps(\"video/x-raw\"), "
          "Presence::Request);",
          "addSometimesSrcPort(\"late\",",
          "sinkPort(\"box\")->setDefault(Buffer::fromPod(static_cast<float>(0."
          "5)));",
          "std::vector<std::unique_ptr<TaskDriver>> drivers_;",
          "primaryInput() { return \"a\"; }"}) {
      GPS_CHECK(Contains(text, part));
    }
    GPS_CHECK(!Contains(text, "barrier_"));
    s.coordination = Coordination::kPtsWindow;
    text = Generate(s).source;
    GPS_CHECK(
        Contains(text,
                 "barrier_.setPorts({sinkPort(\"a\"), sinkPort(\"b\")});") &&
        Contains(text, "PtsWindow{20 * GST_MSECOND}") &&
        !Contains(text, "drivers_"));
    const std::string cmake = Generate(s).cmake;
    GPS_CHECK(Contains(cmake, "find_package(OpenCV REQUIRED)\n") &&
              Contains(cmake, "IMPORTED_TARGET one two)\n"));
  }
  {  // in parts: frozen ones from the definition, holes the author's
    const Spec s = spec({sink, src});
    const std::string text = Generate(s).source;
    GPS_CHECK(gps::forge::HasParts(text));
    GPS_CHECK(gps::forge::ChangedFrozen(s, text).empty());
    GPS_CHECK(Contains(text, "// gps:hole work\n        (void)frame;"));
    GPS_CHECK(!Contains(text, "github") && !Contains(text, "textBuffer") &&
              !Contains(text, "throw") && !Contains(text, "barrier.h"));
    const std::string touched =
        Replaced(text, "return isInPlace();", "return false;");
    GPS_CHECK((gps::forge::ChangedFrozen(s, touched) ==
               std::vector<std::string>{"machinery"}));
    auto mended = Regenerate(s, {touched, Generate(s).cmake});
    GPS_CHECK(std::get<Files>(mended).source == text);  // put back
    const std::string holeless =
        Replaced(text, "// gps:hole work\n", "// gps:frozen work\n");
    GPS_CHECK(std::holds_alternative<std::string>(
        Regenerate(s, {holeless, Generate(s).cmake})));
  }
  {  // a general element: the stream keeps its id; no batch when independent
    const Port in = port("in", Direction::kSink);
    const std::string text = Generate(spec({in, src})).source;
    GPS_CHECK(Contains(text, "src->setStreamId(") &&
              !Contains(text, "processBatch") &&
              !Contains(text, "commitPreroll"));
    GPS_CHECK(Contains(Generate(spec({in})).source, "commitPreroll();"));
  }
  {  // made before step 11a: only v2's regions change
    const Spec s = spec({sink, src});
    const Files old{
        "// mine\n// BEGIN GPS_PLUGIN_SPEC\nold\n// END GPS_PLUGIN_SPEC\n"
        "// BEGIN GPS_PLUGIN_PROPERTIES\n// END GPS_PLUGIN_PROPERTIES\n",
        "# BEGIN GPS_PLUGIN_DEPENDENCIES\n# END GPS_PLUGIN_DEPENDENCIES\n"};
    auto r = Regenerate(s, old);
    GPS_CHECK(std::holds_alternative<Files>(r) &&
              Contains(std::get<Files>(r).source, "// mine\n") &&
              Contains(std::get<Files>(r).source, "b.setMetadata(") &&
              !Contains(std::get<Files>(r).source, "old\n"));
  }
  {  // a changed definition: the author's code stays, the regions are new
    Spec s = spec({sink, src});
    Files f = Generate(s);
    f.source = Replaced(f.source, "(void)frame;", "mine(frame);");
    f.source = Replaced(f.source, "// gps:hole helpers\n",
                        "// gps:hole helpers\n    // the end\n");
    f.cmake += "# mine\n";
    s.long_name = "New name";
    s.properties = {property("level", PropertyType::kInt, "3")};
    s.extra_pkg_config = {"opencv4"};
    auto r = Regenerate(s, f);
    GPS_CHECK(std::holds_alternative<Files>(r));
    const Files next = std::get<Files>(r);
    GPS_CHECK(Contains(next.source, "mine(frame);") &&
              Contains(next.source, "// the end\n") &&
              Contains(next.source, "\"New name\"") &&
              !Contains(next.source, "My element") &&
              Contains(next.source, "prop_level_ = int32_t{3LL}"));
    GPS_CHECK(Contains(next.cmake, "opencv4") &&
              Contains(next.cmake, "# mine\n"));
    GPS_CHECK(std::get<Files>(Regenerate(spec({sink, src}), next)).source ==
              f.source);  // and back

    Files dos{Replaced(f.source, "\n", "\r\n"),
              Replaced(f.cmake, "\n", "\r\n")};
    r = Regenerate(s, dos);
    GPS_CHECK(std::holds_alternative<Files>(r) &&
              std::get<Files>(r).source ==
                  Replaced(next.source, "\n", "\r\n") &&
              std::get<Files>(r).cmake == Replaced(next.cmake, "\n", "\r\n"));

    const std::string restore =
                          "Restore the GPS_PLUGIN_SPEC markers before editing "
                          "the specification.",
                      pair = "Use exactly one ordered pair of GPS_PLUGIN_";
    // Made before step 11a: v2's markers.
    const std::string old =
        "// BEGIN GPS_PLUGIN_SPEC\n// END GPS_PLUGIN_SPEC\n"
        "// BEGIN GPS_PLUGIN_PROPERTIES\n// END GPS_PLUGIN_PROPERTIES\n";
    GPS_CHECK_EQ(
        WhyNot(s, {Replaced(old, "// END GPS_PLUGIN_SPEC", "// end"), f.cmake}),
        restore);
    GPS_CHECK_EQ(WhyNot(s, {Replaced(old, "// BEGIN GPS_PLUGIN_SPEC",
                                     " // BEGIN GPS_PLUGIN_SPEC"),
                            f.cmake}),
                 restore);  // not a whole line
    GPS_CHECK_EQ(WhyNot(s, {old + "// BEGIN GPS_PLUGIN_PROPERTIES\n", f.cmake}),
                 pair + "PROPERTIES markers.");
    GPS_CHECK(Contains(WhyNot(s, {f.source + "int x;\n", f.cmake}),
                       ": outside every part"));
    GPS_CHECK_EQ(WhyNot(s, {f.source,
                            "# END GPS_PLUGIN_DEPENDENCIES\n# BEGIN "
                            "GPS_PLUGIN_DEPENDENCIES\n"}),
                 pair + "DEPENDENCIES markers.");
    GPS_CHECK_EQ(
        WhyNot(s, {f.source, ""}),
        std::string("Restore the GPS_PLUGIN_DEPENDENCIES markers before "
                    "editing the specification."));
  }
  return gps::testing::Finish("codegen_test");
}
