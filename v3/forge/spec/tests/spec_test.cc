// spec_test.cc – forge.spec: plugin.json there and back, each rule broken once,
// and what a definition means.
// SPDX-License-Identifier: MIT
#include "forge/spec/spec.h"

#include <cfloat>

#include "testing/check.h"

using namespace gps;
using namespace gps::forge;

namespace {

std::string whyNot(const std::string& text) {
  auto r = specOf(text);
  return std::holds_alternative<std::string>(r) ? std::get<std::string>(r) : "";
}

Spec read(const std::string& text) {
  auto r = specOf(text);
  if (auto* why = std::get_if<std::string>(&r))
    std::printf("   %s\n", why->c_str());
  CHECK(std::holds_alternative<Spec>(r));
  return std::holds_alternative<Spec>(r) ? std::get<Spec>(r) : Spec{};
}

std::string text(const Spec& spec) {
  json::Writer w;
  w.beginObject();
  write(w, spec);
  w.end();
  return w.str();
}

Port port(const std::string& name, Direction direction,
          Caps caps = Caps::VideoRaw) {
  Port p;
  p.name = name;
  p.direction = direction;
  p.caps = caps;
  return p;
}

Spec filter() {
  Spec s;
  s.id = "my_filter";
  s.longName = "My filter";
  s.ports = {port("sink", Direction::Sink), port("src", Direction::Src)};
  return s;
}

Property number(PropertyType type, const std::string& value = "",
                const std::string& min = "", const std::string& max = "") {
  Property p;
  p.name = "p";
  p.type = type;
  p.defaultValue = value;
  p.min = min;
  p.max = max;
  return p;
}

}  // namespace

int main() {
  {  // every field there and back
    Spec s = filter();
    s.description = "\"Quoted\" ğ\n";
    s.klass = "Filter/Effect/Video";
    s.author = "Me", s.version = "2", s.license = "MIT";
    s.archetype = Archetype::GeneralElement;
    s.live = s.clockSync = true;
    s.coordination = Coordination::PtsWindow;
    s.toleranceMs = 7;
    Port in = port("q1", Direction::Sink, Caps::CustomMime);
    in.capsDetail = "application/x-float";
    in.input = Input::BoundedQueue;
    in.queueCapacity = 3;
    in.overflow = Overflow::DropOldest;
    Port in2 = in;
    in2.name = "q2";
    Port late = port("late", Direction::Src);
    late.presence = Presence::Sometimes;
    s.ports = {in, in2, late};
    Property p = number(PropertyType::Double, "0.5", "0", "1");
    p.nick = "P", p.blurb = "B", p.mutability = Mutability::Ready,
    p.controllable = true;
    s.properties = {p};
    s.extraPkgConfig = {"opencv4"};
    s.extraFindPackages = {"OpenCV"};
    const std::string json = text(s);
    CHECK_EQ(text(read(json)), json);
    for (const char* part :
         {"\"schema\":1", "\"capsPreset\":\"CustomMime\"",
          "\"inputMode\":\"BoundedQueue\"", "\"default\":\"0.5\"",
          "\"overflowPolicy\":\"DropOldest\"", "\"presence\":\"Sometimes\"",
          "\"mutability\":\"Ready\"", "\"toleranceMs\":7"})
      CHECK(testing::contains(json, part));
  }
  {  // what is left out
    const Spec s = read(
        R"({"id":"a","longName":"A","ports":[{"name":"sink"},{"name":"src","direction":"Src"}],"properties":[{"name":"p"}]})");
    CHECK(s.author == "GstPipeStudio" && s.version == "0.1.0" &&
          s.license == "LGPL" && s.toleranceMs == 20 && !s.live);
    CHECK(s.ports.size() == 2 && s.ports[0].queueCapacity == 8 &&
          s.ports[0].caps == Caps::VideoRaw);
    CHECK(s.properties.size() == 1 &&
          s.properties[0].type == PropertyType::Int &&
          s.properties[0].mutability == Mutability::Playing);
  }
  {  // what cannot be read
    const std::string head =
        R"({"id":"a","longName":"A","ports":[{"name":"sink"}])";
    CHECK_EQ(whyNot("{"),
             std::string("The element definition is not valid JSON."));
    CHECK_EQ(whyNot("[]"),
             std::string("The element definition must be a JSON object."));
    CHECK_EQ(whyNot(head + R"(,"schema":2})"),
             std::string("Unsupported plugin manifest schema."));
    CHECK_EQ(whyNot(head + R"(,"schema":"1"})"),
             std::string("Unsupported plugin manifest schema."));
    CHECK_EQ(whyNot(head + R"(,"schema":1})"), std::string());
    CHECK_EQ(whyNot(head + R"(,"archetype":"Magic"})"),
             std::string("Unknown plugin archetype."));
    CHECK_EQ(whyNot(head + R"(,"coordination":"x"})"),
             std::string("Unknown queue coordination mode."));
    CHECK_EQ(
        whyNot(
            R"({"id":"a","longName":"A","ports":[{"name":"sink","presence":"x"}]})"),
        std::string("Unknown port option."));
    CHECK_EQ(whyNot(head + R"(,"properties":[{"name":"p","type":"x"}]})"),
             std::string("Unknown property option."));
    const std::string unknown = "unknown key in the element definition: ";
    CHECK_EQ(whyNot(head + R"(,"binaryOnly":true})"), unknown + "binaryOnly");
    CHECK_EQ(
        whyNot(
            R"({"id":"a","longName":"A","ports":[{"name":"sink","schema":1}]})"),
        unknown + "schema");
    CHECK_EQ(
        whyNot(head + R"(,"properties":[{"name":"p","defaultValue":"5"}]})"),
        unknown + "defaultValue");
    CHECK_EQ(
        whyNot(head + R"(,"properties":[{"name":"p","default":5}]})"),
        std::string("\"default\" in the element definition must be a string."));
    CHECK_EQ(whyNot(head + R"(,"toleranceMs":1.5})"),
             std::string("\"toleranceMs\" in the element definition must be a "
                         "whole number."));
    CHECK_EQ(whyNot(head + R"(,"live":"true"})"),
             std::string(
                 "\"live\" in the element definition must be true or false."));
    CHECK_EQ(
        whyNot(R"({"id":"a","longName":"A","ports":{}})"),
        std::string("\"ports\" in the element definition must be a list."));
    CHECK_EQ(whyNot(R"({"id":"a","longName":"A","ports":["sink"]})"),
             std::string("The element definition must be a JSON object."));
    CHECK_EQ(
        whyNot(head + R"(,"extraPkgConfig":[1]})"),
        std::string(
            "\"extraPkgConfig\" in the element definition must be a string."));
  }
  {  // each rule, broken once
    struct Case {
      const char* why;
      void (*breakIt)(Spec&);
    };
    const Case cases[]{
        {"Use a lowercase factory ID", [](Spec& s) { s.id = "My"; }},
        {"Use a lowercase factory ID", [](Spec& s) { s.id = ""; }},
        {"Use a lowercase factory ID", [](Spec& s) { s.id = "a/../b"; }},
        {"Use a lowercase factory ID", [](Spec& s) { s.id = "a\n"; }},
        {"Enter a display name.", [](Spec& s) { s.longName = "  "; }},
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
         [](Spec& s) { s.ports[0].caps = Caps::CustomMime; }},
        {"Sometimes pads are supported on outputs.",
         [](Spec& s) { s.ports[0].presence = Presence::Sometimes; }},
        {"The generated Request input uses Direct mode.",
         [](Spec& s) {
           s.ports[0].presence = Presence::Request;
           s.ports[0].input = Input::Mailbox;
         }},
        {"Queue capacity must be positive.",
         [](Spec& s) {
           s.ports[0].input = Input::BoundedQueue;
           s.ports[0].queueCapacity = 0;
         }},
        {"Enter a finite number for the mailbox default on m.",
         [](Spec& s) {
           Port m = port("m", Direction::Sink, Caps::CustomMime);
           m.capsDetail = "application/x-float", m.input = Input::Mailbox,
           m.mailboxDefault = "1e99";
           s.ports.push_back(m);
         }},
        {"This archetype requires its standard number",
         [](Spec& s) { s.archetype = Archetype::Source; }},
        {"This archetype requires its standard number",
         [](Spec& s) {
           s.archetype = Archetype::Transform;
           s.ports.pop_back();
         }},
        {"Use the standard Direct sink and/or src ports",
         [](Spec& s) {
           s.archetype = Archetype::Transform;
           s.ports[0].name = "in";
         }},
        {"VideoFilter requires system-memory raw video caps.",
         [](Spec& s) {
           s.archetype = Archetype::VideoFilter;
           s.ports[1].caps = Caps::VideoNvmm;
         }},
        {"AudioFilter requires raw audio caps.",
         [](Spec& s) { s.archetype = Archetype::AudioFilter; }},
        {"Queue coordination needs at least two",
         [](Spec& s) { s.coordination = Coordination::AllReady; }},
        {"The PTS tolerance must be zero or greater.",
         [](Spec& s) {
           s.ports[0].input = Input::BoundedQueue;
           s.ports.push_back(s.ports[0]);
           s.ports[2].name = "b";
           s.coordination = Coordination::PtsWindow, s.toleranceMs = -1;
         }},
        {"Enter a valid URI scheme for a Source archetype.",
         [](Spec& s) { s.uriProtocol = "my"; }},
        {"Enter a valid URI scheme for a Source archetype.",
         [](Spec& s) {
           s.ports.erase(s.ports.begin());
           s.uriProtocol = "My";
         }},
        {"Invalid, reserved or duplicate property name: name",
         [](Spec& s) {
           s.properties = {number(PropertyType::Int)};
           s.properties[0].name = "name";
         }},
        {"Invalid, reserved or duplicate property name: a-b",
         [](Spec& s) {
           s.properties = {number(PropertyType::Int),
                           number(PropertyType::Int)};
           s.properties[0].name = "a_b", s.properties[1].name = "a-b";
         }},
        {"Check the default, minimum and maximum for property p.",
         [](Spec& s) { s.properties = {number(PropertyType::Int, "5", "6")}; }},
        {"Check the default, minimum and maximum for property p.",
         [](Spec& s) { s.properties = {number(PropertyType::Bool, "maybe")}; }},
        {"Invalid dependency name: x) execute_process(",
         [](Spec& s) { s.extraPkgConfig = {"x) execute_process("}; }},
        {"Invalid dependency name: -x",
         [](Spec& s) { s.extraFindPackages = {"-x"}; }},
    };
    CHECK(!problem(filter()));
    for (const Case& c : cases) {
      Spec s = filter();
      c.breakIt(s);
      const auto why = problem(s);
      CHECK(why && why->rfind(c.why, 0) == 0);
      if (!why || why->rfind(c.why, 0) != 0)
        std::printf("   wanted: %s\n   got: %s\n", c.why,
                    why ? why->c_str() : "nothing");
    }
    Spec s = filter();  // and what is allowed
    s.ports[0].name = "sink_%u", s.ports[0].presence = Presence::Request;
    s.extraFindPackages = {"Open.CV-4+"};
    CHECK(!problem(s));
    s = filter();
    s.ports.erase(s.ports.begin());
    s.uriProtocol = "x+y.z-1";
    CHECK(!problem(s));
  }
  {  // Auto
    auto kind = [](std::vector<Port> ports) {
      Spec s = filter();
      s.ports = std::move(ports);
      return resolved(s);
    };
    const Port sink = port("sink", Direction::Sink),
               src = port("src", Direction::Src);
    const Port asink = port("sink", Direction::Sink, Caps::AudioRaw),
               asrc = port("src", Direction::Src, Caps::AudioRaw);
    CHECK(kind({sink, src}) == Archetype::VideoFilter &&
          kind({src, sink}) == Archetype::VideoFilter);
    CHECK(kind({asink, asrc}) == Archetype::AudioFilter &&
          kind({sink, asrc}) == Archetype::Transform);
    CHECK(kind({sink}) == Archetype::Sink && kind({src}) == Archetype::Source);
    CHECK(kind({port("in", Direction::Sink), src}) ==
          Archetype::GeneralElement);
    Port queued = sink;
    queued.input = Input::BoundedQueue;
    CHECK(kind({queued, src}) == Archetype::GeneralElement);
    Spec s = filter();
    s.archetype = Archetype::Transform;
    CHECK(resolved(s) == Archetype::Transform);
  }
  {  // caps and category
    Port p = port("sink", Direction::Sink);
    CHECK_EQ(capsText(p), std::string("video/x-raw"));
    p.capsDetail = " RGBA,NV12 ";
    CHECK_EQ(capsText(p),
             std::string("video/x-raw,format=(string){RGBA,NV12}"));
    p.capsDetail = ",width=3";
    CHECK_EQ(capsText(p), std::string("video/x-raw,width=3"));
    p.caps = Caps::ByteStream, p.capsDetail = "x";
    CHECK_EQ(capsText(p), std::string("application/octet-stream"));
    p.caps = Caps::Any;
    CHECK_EQ(capsText(p), std::string("ANY"));
    Spec s = filter();
    CHECK_EQ(category(s), std::string("Filter"));
    s.ports.pop_back();
    CHECK_EQ(category(s), std::string("Sink"));
    s.klass = "Codec";
    CHECK_EQ(category(s), std::string("Codec"));
  }
  {  // numbers
    auto i = rangeOf(number(PropertyType::Int, " +5 "));
    CHECK(i && std::get<std::int64_t>(i->value) == 5 &&
          std::get<std::int64_t>(i->min) == INT32_MIN &&
          std::get<std::int64_t>(i->max) == INT32_MAX);
    auto u = rangeOf(number(PropertyType::UInt64, "18446744073709551615"));
    CHECK(u && std::get<std::uint64_t>(u->value) == UINT64_MAX &&
          std::get<std::uint64_t>(u->min) == 0);
    auto f = rangeOf(number(PropertyType::Float, "0.1"));
    CHECK(f && std::get<double>(f->value) == static_cast<double>(0.1f) &&
          std::get<double>(f->max) == static_cast<double>(FLT_MAX) &&
          std::get<double>(f->min) == -static_cast<double>(FLT_MAX));
    auto d = rangeOf(number(PropertyType::Double, "1e300", "-1", ""));
    CHECK(d && std::get<double>(d->value) == 1e300 &&
          std::get<double>(d->min) == -1 &&
          std::get<double>(d->max) == DBL_MAX);
    CHECK(rangeOf(number(PropertyType::Int64, "-9223372036854775808")));
    for (const Property& bad :
         {number(PropertyType::Int, "2147483648"),
          number(PropertyType::UInt, "-1"), number(PropertyType::Int, "1.5"),
          number(PropertyType::Int, "0x10"),
          number(PropertyType::Float, "1e39"),
          number(PropertyType::Double, "nan"),
          number(PropertyType::Double, "1,5"),
          number(PropertyType::Int, "0", "1"),
          number(PropertyType::Int, "9", "", "8")})
      CHECK(!rangeOf(bad));
    CHECK(boolOf(" TRUE ") == true && boolOf("1") == true &&
          boolOf("") == false && boolOf("0") == false && !boolOf("yes"));
  }
  CHECK_EQ(sourceFile("a"), std::string("a.cpp"));
  CHECK_EQ(moduleFile("a"), std::string("libgsta.so"));
  return gps::testing::finish("spec_test");
}
