// spec_test.cc – forge.spec: plugin.json there and back, each rule broken once,
// and what a definition means.
// SPDX-License-Identifier: MIT
#include "forge/spec/spec.h"

#include <cfloat>
#include <cstdint>
#include <cstdio>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "json/json.h"
#include "testing/check.h"

namespace json = gps::json;
namespace testing = gps::testing;
using gps::forge::Archetype;
using gps::forge::BoolOf;
using gps::forge::Caps;
using gps::forge::CapsText;
using gps::forge::Category;
using gps::forge::Coordination;
using gps::forge::Direction;
using gps::forge::Input;
using gps::forge::ModuleFile;
using gps::forge::Mutability;
using gps::forge::Overflow;
using gps::forge::Port;
using gps::forge::Presence;
using gps::forge::Problem;
using gps::forge::Property;
using gps::forge::PropertyType;
using gps::forge::RangeOf;
using gps::forge::Resolved;
using gps::forge::SourceFile;
using gps::forge::Spec;
using gps::forge::SpecOf;
using gps::forge::Write;
using gps::json::Number;

namespace {

std::string WhyNot(const std::string& text) {
  auto r = SpecOf(text);
  return std::holds_alternative<std::string>(r) ? std::get<std::string>(r) : "";
}

Spec Read(const std::string& text) {
  auto r = SpecOf(text);
  if (auto* why = std::get_if<std::string>(&r)) {
    std::printf("   %s\n", why->c_str());
  }
  GPS_CHECK(std::holds_alternative<Spec>(r));
  return std::holds_alternative<Spec>(r) ? std::get<Spec>(r) : Spec{};
}

std::string Text(const Spec& spec) {
  json::Writer w;
  w.BeginObject();
  Write(w, spec);
  w.End();
  return w.str();
}

Port port(const std::string& name, Direction direction,
          Caps caps = Caps::kVideoRaw) {
  Port p;
  p.name = name;
  p.direction = direction;
  p.caps = caps;
  return p;
}

Spec Filter() {
  Spec s;
  s.id = "my_filter";
  s.long_name = "My filter";
  s.ports = {port("sink", Direction::kSink), port("src", Direction::kSrc)};
  return s;
}

Property Number(PropertyType type, const std::string& value = "",
                const std::string& min = "", const std::string& max = "") {
  Property p;
  p.name = "p";
  p.type = type;
  p.default_value = value;
  p.min = min;
  p.max = max;
  return p;
}

}  // namespace

int main() {
  {  // every field there and back
    Spec s = Filter();
    s.description = "\"Quoted\" ğ\n";
    s.klass = "Filter/Effect/Video";
    s.author = "Me", s.version = "2", s.license = "MIT";
    s.archetype = Archetype::kGeneralElement;
    s.live = s.clock_sync = true;
    s.coordination = Coordination::kPtsWindow;
    s.tolerance_ms = 7;
    Port in = port("q1", Direction::kSink, Caps::kCustomMime);
    in.caps_detail = "application/x-float";
    in.input = Input::kBoundedQueue;
    in.queue_capacity = 3;
    in.overflow = Overflow::kDropOldest;
    Port in2 = in;
    in2.name = "q2";
    Port late = port("late", Direction::kSrc);
    late.presence = Presence::kSometimes;
    s.ports = {in, in2, late};
    Property p = Number(PropertyType::kDouble, "0.5", "0", "1");
    p.nick = "P", p.blurb = "B", p.mutability = Mutability::kReady,
    p.controllable = true;
    s.properties = {p};
    s.extra_pkg_config = {"opencv4"};
    s.extra_find_packages = {"OpenCV"};
    const std::string json = Text(s);
    GPS_CHECK_EQ(Text(Read(json)), json);
    for (const char* part :
         {"\"schema\":1", "\"capsPreset\":\"CustomMime\"",
          "\"inputMode\":\"BoundedQueue\"", "\"default\":\"0.5\"",
          "\"overflowPolicy\":\"DropOldest\"", "\"presence\":\"Sometimes\"",
          "\"mutability\":\"Ready\"", "\"toleranceMs\":7"}) {
      GPS_CHECK(testing::Contains(json, part));
    }
  }
  {  // what is left out
    const Spec s = Read(
        R"({"id":"a","longName":"A","ports":[{"name":"sink"},{"name":"src","direction":"Src"}],"properties":[{"name":"p"}]})");
    GPS_CHECK(s.author == "GstPipeStudio" && s.version == "0.1.0" &&
              s.license == "LGPL" && s.tolerance_ms == 20 && !s.live);
    GPS_CHECK(s.ports.size() == 2 && s.ports[0].queue_capacity == 8 &&
              s.ports[0].caps == Caps::kVideoRaw);
    GPS_CHECK(s.properties.size() == 1 &&
              s.properties[0].type == PropertyType::kInt &&
              s.properties[0].mutability == Mutability::kPlaying);
  }
  {  // what cannot be read
    const std::string head =
        R"({"id":"a","longName":"A","ports":[{"name":"sink"}])";
    GPS_CHECK_EQ(WhyNot("{"),
                 std::string("The element definition is not valid JSON."));
    GPS_CHECK_EQ(WhyNot("[]"),
                 std::string("The element definition must be a JSON object."));
    GPS_CHECK_EQ(WhyNot(head + R"(,"schema":2})"),
                 std::string("Unsupported plugin manifest schema."));
    GPS_CHECK_EQ(WhyNot(head + R"(,"schema":"1"})"),
                 std::string("Unsupported plugin manifest schema."));
    GPS_CHECK_EQ(WhyNot(head + R"(,"schema":1})"), std::string());
    GPS_CHECK_EQ(WhyNot(head + R"(,"archetype":"Magic"})"),
                 std::string("Unknown plugin archetype."));
    GPS_CHECK_EQ(WhyNot(head + R"(,"coordination":"x"})"),
                 std::string("Unknown queue coordination mode."));
    GPS_CHECK_EQ(
        WhyNot(
            R"({"id":"a","longName":"A","ports":[{"name":"sink","presence":"x"}]})"),
        std::string("Unknown port option."));
    GPS_CHECK_EQ(WhyNot(head + R"(,"properties":[{"name":"p","type":"x"}]})"),
                 std::string("Unknown property option."));
    const std::string unknown = "unknown key in the element definition: ";
    GPS_CHECK_EQ(WhyNot(head + R"(,"binaryOnly":true})"),
                 unknown + "binaryOnly");
    GPS_CHECK_EQ(
        WhyNot(
            R"({"id":"a","longName":"A","ports":[{"name":"sink","schema":1}]})"),
        unknown + "schema");
    GPS_CHECK_EQ(
        WhyNot(head + R"(,"properties":[{"name":"p","defaultValue":"5"}]})"),
        unknown + "defaultValue");
    GPS_CHECK_EQ(
        WhyNot(head + R"(,"properties":[{"name":"p","default":5}]})"),
        std::string("\"default\" in the element definition must be a string."));
    GPS_CHECK_EQ(
        WhyNot(head + R"(,"toleranceMs":1.5})"),
        std::string("\"toleranceMs\" in the element definition must be a "
                    "whole number."));
    GPS_CHECK_EQ(
        WhyNot(head + R"(,"live":"true"})"),
        std::string(
            "\"live\" in the element definition must be true or false."));
    GPS_CHECK_EQ(
        WhyNot(R"({"id":"a","longName":"A","ports":{}})"),
        std::string("\"ports\" in the element definition must be a list."));
    GPS_CHECK_EQ(WhyNot(R"({"id":"a","longName":"A","ports":["sink"]})"),
                 std::string("The element definition must be a JSON object."));
    GPS_CHECK_EQ(
        WhyNot(head + R"(,"extraPkgConfig":[1]})"),
        std::string(
            "\"extraPkgConfig\" in the element definition must be a string."));
  }
  {  // each rule, broken once
    struct Case {
      const char* why;
      void (*break_it)(Spec&);
    };
    const Case cases[]{
        {"Use a lowercase factory ID", [](Spec& s) { s.id = "My"; }},
        {"Use a lowercase factory ID", [](Spec& s) { s.id = ""; }},
        {"Use a lowercase factory ID", [](Spec& s) { s.id = "a/../b"; }},
        {"Use a lowercase factory ID", [](Spec& s) { s.id = "a\n"; }},
        {"Enter a display name.", [](Spec& s) { s.long_name = "  "; }},
        {"Enter an author, version and license.",
         [](Spec& s) { s.author = ""; }},
        {"Enter an author, version and license.",
         [](Spec& s) { s.version = " "; }},
        {"Enter an author, version and license.",
         [](Spec& s) { s.license = ""; }},
        {"Add at least one port.", [](Spec& s) { s.ports.clear(); }},
        {"Invalid or duplicate port name: 1a",
         [](Spec& s) { s.ports[0].name = "1a"; }},
        {"Invalid or duplicate port name: src",
         [](Spec& s) { s.ports[0].name = "src"; }},
        {"Invalid or duplicate port name: sink_%u",
         [](Spec& s) { s.ports[0].name = "sink_%u"; }},  // only Request pads
        {"Enter caps for port sink.",
         [](Spec& s) { s.ports[0].caps = Caps::kCustomMime; }},
        {"Sometimes pads are supported on outputs.",
         [](Spec& s) { s.ports[0].presence = Presence::kSometimes; }},
        {"The generated Request input uses Direct mode.",
         [](Spec& s) {
           s.ports[0].presence = Presence::kRequest;
           s.ports[0].input = Input::kMailbox;
         }},
        {"Queue capacity must be positive.",
         [](Spec& s) {
           s.ports[0].input = Input::kBoundedQueue;
           s.ports[0].queue_capacity = 0;
         }},
        {"Enter a finite number for the mailbox default on m.",
         [](Spec& s) {
           Port m = port("m", Direction::kSink, Caps::kCustomMime);
           m.caps_detail = "application/x-float", m.input = Input::kMailbox,
           m.mailbox_default = "1e99";
           s.ports.push_back(m);
         }},
        {"This archetype requires its standard number",
         [](Spec& s) { s.archetype = Archetype::kSource; }},
        {"This archetype requires its standard number",
         [](Spec& s) {
           s.archetype = Archetype::kTransform;
           s.ports.pop_back();
         }},
        {"Use the standard Direct sink and/or src ports",
         [](Spec& s) {
           s.archetype = Archetype::kTransform;
           s.ports[0].name = "in";
         }},
        {"VideoFilter requires system-memory raw video caps.",
         [](Spec& s) {
           s.archetype = Archetype::kVideoFilter;
           s.ports[1].caps = Caps::kVideoNvmm;
         }},
        {"AudioFilter requires raw audio caps.",
         [](Spec& s) { s.archetype = Archetype::kAudioFilter; }},
        {"Queue coordination needs at least two",
         [](Spec& s) { s.coordination = Coordination::kAllReady; }},
        {"The PTS tolerance must be zero or greater.",
         [](Spec& s) {
           s.ports[0].input = Input::kBoundedQueue;
           s.ports.push_back(s.ports[0]);
           s.ports[2].name = "b";
           s.coordination = Coordination::kPtsWindow, s.tolerance_ms = -1;
         }},
        {"Enter a valid URI scheme for a Source archetype.",
         [](Spec& s) { s.uri_protocol = "my"; }},
        {"Enter a valid URI scheme for a Source archetype.",
         [](Spec& s) {
           s.ports.erase(s.ports.begin());
           s.uri_protocol = "My";
         }},
        {"Invalid, reserved or duplicate property name: name",
         [](Spec& s) {
           s.properties = {Number(PropertyType::kInt)};
           s.properties[0].name = "name";
         }},
        {"Invalid, reserved or duplicate property name: a-b",
         [](Spec& s) {
           s.properties = {Number(PropertyType::kInt),
                           Number(PropertyType::kInt)};
           s.properties[0].name = "a_b", s.properties[1].name = "a-b";
         }},
        {"Check the default, minimum and maximum for property p.",
         [](Spec& s) {
           s.properties = {Number(PropertyType::kInt, "5", "6")};
         }},
        {"Check the default, minimum and maximum for property p.",
         [](Spec& s) {
           s.properties = {Number(PropertyType::kBool, "maybe")};
         }},
        {"Invalid dependency name: x) execute_process(",
         [](Spec& s) { s.extra_pkg_config = {"x) execute_process("}; }},
        {"Invalid dependency name: -x",
         [](Spec& s) { s.extra_find_packages = {"-x"}; }},
    };
    GPS_CHECK(!Problem(Filter()));
    for (const Case& c : cases) {
      Spec s = Filter();
      c.break_it(s);
      const auto why = Problem(s);
      GPS_CHECK(why && why->rfind(c.why, 0) == 0);
      if (!why || why->rfind(c.why, 0) != 0) {
        std::printf("   wanted: %s\n   got: %s\n", c.why,
                    why ? why->c_str() : "nothing");
      }
    }
    Spec s = Filter();  // and what is allowed
    s.ports[0].name = "sink_%u", s.ports[0].presence = Presence::kRequest;
    s.extra_find_packages = {"Open.CV-4+"};
    GPS_CHECK(!Problem(s));
    s = Filter();
    s.ports.erase(s.ports.begin());
    s.uri_protocol = "x+y.z-1";
    GPS_CHECK(!Problem(s));
  }
  {  // Auto
    auto kind = [](std::vector<Port> ports) {
      Spec s = Filter();
      s.ports = std::move(ports);
      return Resolved(s);
    };
    const Port sink = port("sink", Direction::kSink),
               src = port("src", Direction::kSrc);
    const Port asink = port("sink", Direction::kSink, Caps::kAudioRaw),
               asrc = port("src", Direction::kSrc, Caps::kAudioRaw);
    GPS_CHECK(kind({sink, src}) == Archetype::kVideoFilter &&
              kind({src, sink}) == Archetype::kVideoFilter);
    GPS_CHECK(kind({asink, asrc}) == Archetype::kAudioFilter &&
              kind({sink, asrc}) == Archetype::kTransform);
    GPS_CHECK(kind({sink}) == Archetype::kSink &&
              kind({src}) == Archetype::kSource);
    GPS_CHECK(kind({port("in", Direction::kSink), src}) ==
              Archetype::kGeneralElement);
    Port queued = sink;
    queued.input = Input::kBoundedQueue;
    GPS_CHECK(kind({queued, src}) == Archetype::kGeneralElement);
    Spec s = Filter();
    s.archetype = Archetype::kTransform;
    GPS_CHECK(Resolved(s) == Archetype::kTransform);
  }
  {  // caps and category
    Port p = port("sink", Direction::kSink);
    GPS_CHECK_EQ(CapsText(p), std::string("video/x-raw"));
    p.caps_detail = " RGBA,NV12 ";
    GPS_CHECK_EQ(CapsText(p),
                 std::string("video/x-raw,format=(string){RGBA,NV12}"));
    p.caps_detail = ",width=3";
    GPS_CHECK_EQ(CapsText(p), std::string("video/x-raw,width=3"));
    p.caps = Caps::kByteStream, p.caps_detail = "x";
    GPS_CHECK_EQ(CapsText(p), std::string("application/octet-stream"));
    p.caps = Caps::kAny;
    GPS_CHECK_EQ(CapsText(p), std::string("ANY"));
    Spec s = Filter();
    GPS_CHECK_EQ(Category(s), std::string("Filter"));
    s.ports.pop_back();
    GPS_CHECK_EQ(Category(s), std::string("Sink"));
    s.klass = "Codec";
    GPS_CHECK_EQ(Category(s), std::string("Codec"));
  }
  {  // numbers
    auto i = RangeOf(Number(PropertyType::kInt, " +5 "));
    GPS_CHECK(i && std::get<std::int64_t>(i->value) == 5 &&
              std::get<std::int64_t>(i->min) == INT32_MIN &&
              std::get<std::int64_t>(i->max) == INT32_MAX);
    auto u = RangeOf(Number(PropertyType::kUInt64, "18446744073709551615"));
    GPS_CHECK(u && std::get<std::uint64_t>(u->value) == UINT64_MAX &&
              std::get<std::uint64_t>(u->min) == 0);
    auto f = RangeOf(Number(PropertyType::kFloat, "0.1"));
    GPS_CHECK(f && std::get<double>(f->value) == static_cast<double>(0.1f) &&
              std::get<double>(f->max) == static_cast<double>(FLT_MAX) &&
              std::get<double>(f->min) == -static_cast<double>(FLT_MAX));
    auto d = RangeOf(Number(PropertyType::kDouble, "1e300", "-1", ""));
    GPS_CHECK(d && std::get<double>(d->value) == 1e300 &&
              std::get<double>(d->min) == -1 &&
              std::get<double>(d->max) == DBL_MAX);
    GPS_CHECK(RangeOf(Number(PropertyType::kInt64, "-9223372036854775808")));
    for (const Property& bad :
         {Number(PropertyType::kInt, "2147483648"),
          Number(PropertyType::kUInt, "-1"), Number(PropertyType::kInt, "1.5"),
          Number(PropertyType::kInt, "0x10"),
          Number(PropertyType::kFloat, "1e39"),
          Number(PropertyType::kDouble, "nan"),
          Number(PropertyType::kDouble, "1,5"),
          Number(PropertyType::kInt, "0", "1"),
          Number(PropertyType::kInt, "9", "", "8")}) {
      GPS_CHECK(!RangeOf(bad));
    }
    GPS_CHECK(BoolOf(" TRUE ") == true && BoolOf("1") == true &&
              BoolOf("") == false && BoolOf("0") == false && !BoolOf("yes"));
  }
  GPS_CHECK_EQ(SourceFile("a"), std::string("a.cpp"));
  GPS_CHECK_EQ(ModuleFile("a"), std::string("libgsta.so"));
  std::puts("-- the kinds, as a person types them");
  GPS_CHECK(
      gps::forge::Kinds() ==
      std::vector<std::string>({"video-filter", "audio-filter", "transform",
                                "source", "sink", "general-element"}));
  GPS_CHECK(gps::forge::KindOf("video-filter") == Archetype::kVideoFilter);
  GPS_CHECK(gps::forge::KindOf("general-element") ==
            Archetype::kGeneralElement);
  GPS_CHECK(!gps::forge::KindOf("auto") && !gps::forge::KindOf(""));
  std::puts("-- a starter of each archetype follows every rule");
  for (const Archetype a :
       {Archetype::kVideoFilter, Archetype::kAudioFilter, Archetype::kTransform,
        Archetype::kSource, Archetype::kSink, Archetype::kGeneralElement}) {
    const Spec s = gps::forge::Starter("my_el", "My element", a);
    GPS_CHECK(!gps::forge::Problem(s).has_value());
    GPS_CHECK(gps::forge::Resolved(s) == a);
  }
  return gps::testing::Finish("spec_test");
}
