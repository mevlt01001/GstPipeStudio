// codegen_test.cc – forge.codegen: what a definition becomes, and that a
// changed one leaves the author's code alone. That the text compiles and runs
// is tested on gps-element.
// SPDX-License-Identifier: MIT
#include "forge/codegen/codegen.h"

#include "testing/check.h"

using namespace gps::forge;
using gps::testing::contains;

namespace {

Port port(const std::string& name, Direction direction,
          Caps caps = Caps::VideoRaw) {
  Port p;
  p.name = name;
  p.direction = direction;
  p.caps = caps;
  return p;
}

Spec spec(std::vector<Port> ports) {
  Spec s;
  s.id = "my_el";
  s.longName = "My element";
  s.ports = std::move(ports);
  return s;
}

Property property(const std::string& name, PropertyType type,
                  const std::string& value = "", const std::string& min = "",
                  const std::string& max = "") {
  Property p;
  p.name = name;
  p.type = type;
  p.defaultValue = value;
  p.min = min;
  p.max = max;
  return p;
}

std::string replaced(std::string text, const std::string& what,
                     const std::string& with) {
  for (size_t at = 0; (at = text.find(what, at)) != std::string::npos;
       at += with.size())
    text.replace(at, what.size(), with);
  return text;
}

std::string whyNot(const Spec& s, const Files& now) {
  auto r = regenerate(s, now);
  return std::holds_alternative<std::string>(r) ? std::get<std::string>(r) : "";
}

}  // namespace

int main() {
  const Port sink = port("sink", Direction::Sink),
             src = port("src", Direction::Src);
  const Port asink = port("sink", Direction::Sink, Caps::AudioRaw),
             asrc = port("src", Direction::Src, Caps::AudioRaw);
  {  // the base class follows the kind
    Port in = port("in", Direction::Sink);
    const std::pair<Spec, const char*> cases[]{
        {spec({sink, src}), "VideoFilterElement"},
        {spec({asink, asrc}), "AudioFilterElement"},
        {spec({sink, asrc}), "TransformElement"},
        {spec({src}), "SourceElement"},
        {spec({sink}), "SinkElement"},
        {spec({in, src}), "Element"}};
    for (const auto& [s, base] : cases) {
      const Files f = generate(s);
      CHECK(contains(
          f.source,
          std::string("class CustomElement final : public ") + base + " {"));
      CHECK(contains(f.source, "GPS_ELEM_DEFINE_PLUGIN(my_el,") &&
            contains(f.source,
                     "registerElement<CustomElement>(plugin, \"my_el\")"));
      CHECK(contains(f.cmake, "add_library(custom_plugin MODULE my_el.cpp)") &&
            contains(f.cmake, "OUTPUT_NAME gstmy_el "));
      auto again = regenerate(s, f);  // the same definition changes nothing
      CHECK(std::holds_alternative<Files>(again) &&
            std::get<Files>(again).source == f.source &&
            std::get<Files>(again).cmake == f.cmake);
    }
  }
  {  // values as C++
    Spec s = spec({sink, src});
    s.longName =
        "\"Ğ\\\"1";  // quotes, a backslash, two bytes and a digit after them
    s.properties = {property("a-b", PropertyType::Int, "5", "-2147483648", "7"),
                    property("u", PropertyType::UInt64, "18446744073709551615"),
                    property("l", PropertyType::Int64, "-9223372036854775808"),
                    property("f", PropertyType::Float, "0.1", "0", "1e10"),
                    property("d", PropertyType::Double, "0.1"),
                    property("t", PropertyType::Bool, "1"),
                    property("s", PropertyType::String, "x\ny")};
    s.properties[0].mutability = Mutability::Ready,
    s.properties[0].controllable = true;
    const std::string text = generate(s).source;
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
          "    std::string prop_s_ = std::string(\"x\\012y\");"})
      CHECK(contains(text, part));
  }
  {  // ports, coordination and dependencies
    Port a = port("a", Direction::Sink), b = port("b", Direction::Sink);
    a.input = b.input = Input::BoundedQueue;
    b.queueCapacity = 2, b.overflow = Overflow::DropOldest;
    Port request = port("src_%u", Direction::Src),
         late = port("late", Direction::Src);
    request.presence = Presence::Request, late.presence = Presence::Sometimes;
    Port box = port("box", Direction::Sink, Caps::CustomMime);
    box.capsDetail = "application/x-float", box.input = Input::Mailbox,
    box.mailboxDefault = "0.5";
    Spec s = spec({a, b, request, late, box});
    s.extraPkgConfig = {"one", "two"};
    s.extraFindPackages = {"OpenCV"};
    std::string text = generate(s).source;
    for (const char* part :
         {"b.addSinkPort(\"b\", readCaps(\"video/x-raw\"), Presence::Always, "
          "InputMode::BoundedQueue, 2, OverflowPolicy::DropOldest);",
          "b.addSrcPort(\"src_%u\", readCaps(\"video/x-raw\"), "
          "Presence::Request);",
          "addSometimesSrcPort(\"late\",",
          "sinkPort(\"box\")->setDefault(Buffer::fromPod(static_cast<float>(0."
          "5)));",
          "std::vector<std::unique_ptr<TaskDriver>> drivers_;",
          "primaryInput() { return \"a\"; }"})
      CHECK(contains(text, part));
    CHECK(!contains(text, "barrier_"));
    s.coordination = Coordination::PtsWindow;
    text = generate(s).source;
    CHECK(contains(text,
                   "barrier_.setPorts({sinkPort(\"a\"), sinkPort(\"b\")});") &&
          contains(text, "PtsWindow{20 * GST_MSECOND}") &&
          !contains(text, "drivers_"));
    const std::string cmake = generate(s).cmake;
    CHECK(contains(cmake, "find_package(OpenCV REQUIRED)\n") &&
          contains(cmake, "IMPORTED_TARGET one two)\n"));
  }
  {  // a changed definition: the author's code stays, the regions are new
    Spec s = spec({sink, src});
    Files f = generate(s);
    f.source =
        replaced(f.source, "(void)frame;", "mine(frame);") + "// the end\n";
    f.cmake += "# mine\n";
    s.longName = "New name";
    s.properties = {property("level", PropertyType::Int, "3")};
    s.extraPkgConfig = {"opencv4"};
    auto r = regenerate(s, f);
    CHECK(std::holds_alternative<Files>(r));
    const Files next = std::get<Files>(r);
    CHECK(contains(next.source, "mine(frame);") &&
          contains(next.source, "// the end\n") &&
          contains(next.source, "\"New name\"") &&
          !contains(next.source, "My element") &&
          contains(next.source, "prop_level_ = int32_t{3LL}"));
    CHECK(contains(next.cmake, "opencv4") && contains(next.cmake, "# mine\n"));
    CHECK(std::get<Files>(regenerate(spec({sink, src}), next)).source ==
          f.source);  // and back

    Files dos{replaced(f.source, "\n", "\r\n"),
              replaced(f.cmake, "\n", "\r\n")};
    r = regenerate(s, dos);
    CHECK(std::holds_alternative<Files>(r) &&
          std::get<Files>(r).source == replaced(next.source, "\n", "\r\n") &&
          std::get<Files>(r).cmake == replaced(next.cmake, "\n", "\r\n"));

    const std::string restore =
                          "Restore the GPS_PLUGIN_SPEC markers before editing "
                          "the specification.",
                      pair = "Use exactly one ordered pair of GPS_PLUGIN_";
    CHECK_EQ(whyNot(s, {replaced(f.source, "// END GPS_PLUGIN_SPEC", "// end"),
                        f.cmake}),
             restore);
    CHECK_EQ(whyNot(s, {replaced(f.source, "// BEGIN GPS_PLUGIN_SPEC",
                                 " // BEGIN GPS_PLUGIN_SPEC"),
                        f.cmake}),
             restore);  // not a whole line
    CHECK_EQ(
        whyNot(s, {f.source + "// BEGIN GPS_PLUGIN_PROPERTIES\n", f.cmake}),
        pair + "PROPERTIES markers.");
    CHECK_EQ(whyNot(s, {f.source,
                        "# END GPS_PLUGIN_DEPENDENCIES\n# BEGIN "
                        "GPS_PLUGIN_DEPENDENCIES\n"}),
             pair + "DEPENDENCIES markers.");
    CHECK_EQ(whyNot(s, {f.source, ""}),
             std::string("Restore the GPS_PLUGIN_DEPENDENCIES markers before "
                         "editing the specification."));
  }
  return gps::testing::finish("codegen_test");
}
