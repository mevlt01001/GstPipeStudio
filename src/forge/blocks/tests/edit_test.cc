// edit_test.cc – blocks put, taken, moved and changed, read back as a script.
// SPDX-License-Identifier: MIT
#include "forge/blocks/edit.h"

#include <cstdio>
#include <string>

#include "forge/blocks/blocks.h"
#include "forge/script/script.h"
#include "forge/spec/spec.h"
#include "json/json.h"
#include "testing/check.h"

using gps::forge::BlocksOf;
using gps::forge::BlocksScript;
using gps::testing::Contains;

int main() {
  const gps::forge::Spec spec =
      gps::forge::Starter("tint", "Tint", gps::forge::Archetype::kVideoFilter);
  auto blocks = [&](const std::string& script) {
    return BlocksOf(spec, script).json;
  };
  const std::string log = R"({"block":"do","value":{"block":"call","callee":)"
                          R"({"block":"name","name":"log"},"args":[]}})";

  std::puts("-- put: a body that does nothing takes it in its place");
  std::string all = blocks("on frame(f):\n    pass\n");
  BlocksScript s = gps::forge::PutBlock(all, "/hooks/0/body", 5, log);
  GPS_CHECK_EQ(s.script, std::string("on frame(f):\n    log()\n"));
  GPS_CHECK(Contains(gps::forge::PutBlock(all, "/hooks/1/body", 0, log).why,
                     "no body"));

  std::puts("-- a new element's hint goes, the author's own note stays");
  all = blocks(gps::forge::StarterScript(spec));
  s = gps::forge::PutBlock(all, "/hooks/0/body", 1, log);
  GPS_CHECK_EQ(s.script, std::string("on frame(f):\n    log()\n"));
  all = blocks("on frame(f):\n    pass  # later: a border\n");
  s = gps::forge::PutBlock(all, "/hooks/0/body", 0, log);
  GPS_CHECK_EQ(s.script,
               std::string("on frame(f):\n    # later: a border\n    log()\n"));

  std::puts("-- a word of the palette: a value as a step, with its loop");
  const auto entry = [&](const std::string& script) {
    const auto palette = gps::json::Parse(gps::forge::PaletteOf(spec));
    for (const auto& e : palette->items) {
      if (e.Find("script")->text == script) {
        return gps::json::Writer().value(e).str();
      }
    }
    return std::string();
  };
  all = blocks(gps::forge::StarterScript(spec));
  const std::string whole =
      "on frame(f):\n    for p in f.pixels():\n        p.r = 0\n";
  for (const char* word : {"p.r", "p.r = 0"}) {
    s = gps::forge::PutWord(all, "/hooks/0/body", 0, entry(word));
    GPS_CHECK_EQ(s.script, whole);
  }
  all = blocks(
      "on frame(f):\n    for p in f.pixels():\n        if p.x > 9:\n"
      "            pass\n");
  s = gps::forge::PutWord(all, "/hooks/0/body/0/body/0/bodies/0", 0,
                          entry("p.g"));
  GPS_CHECK(Contains(s.script, "if p.x > 9:\n            p.g = 0\n"));
  s = gps::forge::PutWord(all, "/hooks/0/body", 0, entry("f.width"));
  GPS_CHECK(Contains(s.why, "is a value, not a step"));

  std::puts("-- take: the last one leaves a body that does nothing");
  const std::string work =
      "on frame(f):\n    a = 1\n    if a > 0:\n        b = 2\n    c = 3\n";
  all = blocks(work);
  s = gps::forge::TakeBlock(all, "/hooks/0/body/1/bodies/0/0");
  GPS_CHECK_EQ(s.script, std::string("on frame(f):\n    a = 1\n    if a > 0:\n"
                                     "        pass\n    c = 3\n"));
  GPS_CHECK(!gps::forge::TakeBlock(all, "/hooks/0").why.empty());
  GPS_CHECK(!gps::forge::TakeBlock(all, "/hooks/0/body/9").why.empty());
  GPS_CHECK(!gps::forge::TakeBlock(all, "/hooks/0/body/0/value").why.empty());

  std::puts("-- move: down past others, into another, not into itself");
  s = gps::forge::MoveBlock(all, "/hooks/0/body/0", "/hooks/0/body", 3);
  GPS_CHECK_EQ(s.script,
               std::string("on frame(f):\n    if a > 0:\n        b = 2\n"
                           "    c = 3\n    a = 1\n"));
  s = gps::forge::MoveBlock(all, "/hooks/0/body/2", "/hooks/0/body/1/bodies/0",
                            0);
  GPS_CHECK_EQ(s.script, std::string("on frame(f):\n    a = 1\n    if a > 0:\n"
                                     "        c = 3\n        b = 2\n"));
  GPS_CHECK(Contains(gps::forge::MoveBlock(all, "/hooks/0/body/1",
                                           "/hooks/0/body/1/bodies/0", 0)
                         .why,
                     "into itself"));

  std::puts("-- change: a value, a condition, a name; what is no value");
  s = gps::forge::ChangeSlot(all, "/hooks/0/body/0/value", "2 * (3 + 4)");
  GPS_CHECK(Contains(s.script, "    a = 2 * (3 + 4)\n"));
  s = gps::forge::ChangeSlot(all, "/hooks/0/body/1/conditions/0", "a < 9");
  GPS_CHECK(Contains(s.script, "    if a < 9:\n"));
  s = gps::forge::ChangeSlot(all, "/hooks/0/body/0/target/name", "n");
  GPS_CHECK(Contains(s.script, "    n = 1\n"));
  GPS_CHECK(
      !gps::forge::ChangeSlot(all, "/hooks/0/body/0/value", "2 +").why.empty());
  GPS_CHECK(!gps::forge::ChangeSlot(all, "/hooks/0/body/0/value", "1\n    x")
                 .why.empty());
  GPS_CHECK(
      !gps::forge::ChangeSlot(all, "/hooks/0/body/0/target", "3").why.empty());
  all = blocks("on frame(f):\n    cpp:\n        a();\n");
  s = gps::forge::ChangeSlot(all, "/hooks/0/body/0/lines", "b();\nc();");
  GPS_CHECK_EQ(s.script, std::string("on frame(f):\n    cpp:\n        b();\n"
                                     "        c();\n"));

  std::puts("-- the left edge: what is kept, then functions, then the hook");
  std::string text = "on frame(f):\n    pass\n";
  const auto put = [&](const std::string& body, const std::string& word) {
    s = gps::forge::PutWord(blocks(text), body, 0, entry(word));
    GPS_CHECK_EQ(s.why, "");
    text = s.script;
  };
  put("", "count = 0");
  put("/hooks/1/body", "def my_function():");
  put("", "count = 0");  // its name is taken
  GPS_CHECK_EQ(text, std::string("count = 0\ncount_2 = 0\n\n"
                                 "def my_function():\n    pass\n\n"
                                 "on frame(f):\n    pass\n"));
  put("", "number = 0");  // "": the hook's body, wherever the hook stands
  GPS_CHECK(text.ends_with("on frame(f):\n    number = 0\n"));
  put("/hooks/2/body", "return 0");
  GPS_CHECK(Contains(text, "def my_function():\n    return 0\n"));
  put("/hooks/2/body", "p.r");  // it is given the pixel: no loop around it
  put("/hooks/2/body", "p.g");
  GPS_CHECK(Contains(
      text, "my_function(p):\n    p.g = 0\n    p.r = 0\n    return 0\n"));
  {
    const std::string one = "def d(x):\n    pass\n\non frame(f):\n    d(2)\n";
    s = gps::forge::PutWord(blocks(one), "/hooks/0/body", 0, entry("p.r"));
    GPS_CHECK_EQ(s.script,  // and its calls give it one
                 std::string("def d(p, x):\n    p.r = 0\n\n"
                             "on frame(f):\n    d(p, 2)\n"));
    const std::string all_of =
        "def d(f):\n    pass\n\non frame(f):\n    pass\n";
    s = gps::forge::PutWord(blocks(all_of), "/hooks/0/body", 0, entry("p.r"));
    GPS_CHECK(s.script.starts_with("def d(f):\n    for p in f.pixels():\n"));
  }
  GPS_CHECK(!gps::forge::MoveBlock(blocks(text), "/hooks/2", "/hooks/3/body", 0)
                 .why.empty());
  GPS_CHECK(!gps::forge::TakeBlock(blocks(text), "/hooks/3").why.empty());
  text = gps::forge::TakeBlock(blocks(text), "/hooks/2").script;
  text = gps::forge::TakeBlock(blocks(text), "/hooks/0").script;
  GPS_CHECK_EQ(text,
               std::string("count_2 = 0\n\non frame(f):\n    number = 0\n"));

  std::puts("-- a name changed at the left edge changes where it is used");
  text =
      "count = 0\n\ndef mix(a, b):\n    return a - b\n\n"
      "on frame(f):\n    count += mix(count, f.width)\n";
  const auto change = [&](const std::string& slot, const std::string& now) {
    s = gps::forge::ChangeSlot(blocks(text), slot, now);
    GPS_CHECK_EQ(s.why, "");
    text = s.script;
  };
  change("/hooks/0/name", "seen");
  change("/hooks/1/name", "less");
  change("/hooks/1/params", "b, a");
  change("/hooks/2/param", "g");
  GPS_CHECK_EQ(text, std::string("seen = 0\n\ndef less(b, a):\n"
                                 "    return b - a\n\non frame(g):\n"
                                 "    seen += less(seen, g.width)\n"));
  GPS_CHECK(Contains(
      gps::forge::ChangeSlot(blocks(text), "/hooks/0/name", "less").why,
      "is taken"));
  text =
      "def mix(a, b):\n    return a - b\n\non frame(f):\n    print(mix(1, "
      "2))\n";
  change("/hooks/0/params", "b, c, a");  // what its calls give follows
  GPS_CHECK(Contains(text, "def mix(b, c, a):") &&
            Contains(text, "print(mix(2, 0, 1))"));
  change("/hooks/0/params", "a");
  GPS_CHECK(Contains(text, "print(mix(1))"));

  std::puts("-- a step moved works on the pixel there is where it comes to");
  const auto moved = [&](const std::string& from, const std::string& script,
                         const std::string& to) {
    const auto m = gps::forge::MoveBlock(blocks(script), from, to, 0);
    GPS_CHECK_EQ(m.why, "");
    return m.script;
  };
  const std::string loop = "on frame(f):\n    for p in f.pixels():\n        ";
  text = moved("/hooks/1/body/0/body/0",
               "def d():\n    pass\n\n" + loop + "p.r = 0\n        d()\n",
               "/hooks/0/body");
  GPS_CHECK_EQ(text, "def d(p):\n    p.r = 0\n\n" + loop + "d(p)\n");
  text = moved("/hooks/0/body/0", text, "/hooks/1/body");  // and back
  GPS_CHECK(Contains(text,
                     "on frame(f):\n    for p in f.pixels():\n"
                     "        p.r = 0\n    for p in"));
  text = moved("/hooks/0/body/0/body/0", loop + "p.r = 0\n", "/hooks/0/body");
  GPS_CHECK(text.starts_with(loop + "p.r = 0\n"));  // out of its loop
  text = moved("/hooks/0/body/0/body/0",
               loop + "p.r = 0\n    for q in f.pixels():\n        q.g = 0\n",
               "/hooks/0/body/1/body");
  GPS_CHECK(Contains(text, "        q.r = 0\n        q.g = 0\n"));
  text = loop + "p.r = 0\n";
  change("/hooks/0/body/0/variable", "dot");
  GPS_CHECK(Contains(text, "for dot in f.pixels():\n        dot.r = 0\n"));

  std::puts("-- what a detector found: a step stands in the loops it needs");
  text = "on frame(f):\n    pass\n";
  put("/hooks/0/body", "p.r = 0");
  GPS_CHECK_EQ(text, loop + "p.r = 0\n");
  text = "on frame(f):\n    pass\n";
  put("/hooks/0/body", "for p in o.pixels():");
  const std::string objects = "on frame(f):\n    for o in f.objects():\n";
  const std::string dots = objects + "        for p in o.pixels():\n";
  GPS_CHECK_EQ(text, dots + "            pass\n");
  put("/hooks/0/body/0/body/0/body", "p.r = 0");  // the pixels there are
  GPS_CHECK_EQ(text, dots + "            p.r = 0\n");
  text = objects + "        pass\n";
  put("/hooks/0/body/0/body", "p.r = 0");  // the object's, not the frame's
  GPS_CHECK_EQ(text, dots + "            p.r = 0\n");
  put("/hooks/0/body/0/body", "if o.label == \"person\":");
  GPS_CHECK_EQ(text, objects +
                         "        if o.label == \"person\":\n            pass\n"
                         "        for p in o.pixels():\n"
                         "            p.r = 0\n");
  text = moved("/hooks/0/body/0/body/0", dots + "            p.r = 0\n",
               "/hooks/0/body");  // out of both: over the frame's again
  GPS_CHECK(Contains(text,
                     "    for o in f.objects():\n        for p in "
                     "o.pixels():\n            p.r = 0\n"));
  text = moved("/hooks/0/body/0/body/0/body/0", dots + "            p.r = 0\n",
               "/hooks/0/body");
  GPS_CHECK(Contains(text, "    for p in f.pixels():\n        p.r = 0\n"));
  text = "def near():\n    pass\n\n" + objects + "        near()\n";
  put("/hooks/0/body", "if o.label == \"person\":");  // it is given one
  GPS_CHECK(text.starts_with(
      "def near(o):\n    if o.label == \"person\":\n        pass\n"));
  GPS_CHECK(Contains(text, "        near(o)\n"));
  put("/hooks/0/body", "p.r = 0");
  GPS_CHECK(Contains(text, "    for p in o.pixels():\n        p.r = 0\n"));

  std::puts("-- every block of a list can be put in, whatever it holds");
  const gps::forge::Spec filter =
      gps::forge::Starter("e", "E", gps::forge::Archetype::kVideoFilter);
  for (const char* held : {"1", "0.5", "\"car\"", "True"}) {
    const std::string script =
        "my_list = []\n\non frame(f):\n"
        "    my_list.append(" +
        std::string(held) + ")\n    print(my_list)\n";
    const std::string start = gps::forge::BlocksOf(filter, script).json;
    const auto words = gps::json::Parse(gps::forge::PaletteOf(filter, script));
    int lists = 0;
    for (const auto& e : words->items) {
      if (e.Find("shape")->text == "top" ||
          (e.Find("family")->text == "Lists" &&
           e.Find("set") == nullptr)) {  // its colour
        GPS_CHECK_EQ(e.Find("block")->Find("family")->text,
                     e.Find("family")->text);
      }
      if (e.Find("family")->text != "Lists") continue;
      const std::string shape = e.Find("shape")->text;
      if ((shape == "reporter" || shape == "boolean") &&
          e.Find("set") == nullptr) {
        continue;
      }
      const auto made = gps::forge::PutWord(start, "/hooks/1/body", 1,
                                            gps::json::Writer().value(e).str());
      GPS_CHECK_EQ(made.why, "");
      const auto compiled = gps::forge::CompileScript(filter, made.script);
      if (!compiled.Ok()) std::puts(made.script.c_str());
      GPS_CHECK(compiled.Ok());
      ++lists;
    }
    GPS_CHECK(lists >= 6);
  }

  std::puts("-- every block of every kind can be put in a new element");
  for (const auto kind :
       {gps::forge::Archetype::kVideoFilter, gps::forge::Archetype::kTransform,
        gps::forge::Archetype::kAudioFilter, gps::forge::Archetype::kSource,
        gps::forge::Archetype::kSink}) {
    const gps::forge::Spec one = gps::forge::Starter("e", "E", kind);
    const std::string start =
        gps::forge::BlocksOf(one, gps::forge::StarterScript(one)).json;
    const auto all_words = gps::json::Parse(gps::forge::PaletteOf(one));
    for (const auto& e : all_words->items) {
      const std::string shape = e.Find("shape")->text;
      const bool value = shape == "reporter" || shape == "boolean";
      if (shape == "hat" || (value && e.Find("set") == nullptr)) continue;
      const auto made = gps::forge::PutWord(start, "/hooks/0/body", 0,
                                            gps::json::Writer().value(e).str());
      if (e.Find("inside")->text.starts_with("for i") ||
          e.Find("inside")->text.starts_with("def ")) {
        GPS_CHECK(Contains(made.why, "This block goes inside a"));
        continue;
      }
      GPS_CHECK_EQ(made.why, "");
      const auto compiled = gps::forge::CompileScript(one, made.script);
      if (!compiled.Ok()) std::puts(made.script.c_str());
      GPS_CHECK(compiled.Ok());
    }
  }
  return gps::testing::Finish("edit_test");
}
