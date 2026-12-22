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
  put("/hooks/1/body", "def my_function(x):");
  put("", "count = 0");  // its name is taken
  GPS_CHECK_EQ(text, std::string("count = 0\ncount_2 = 0\n\n"
                                 "def my_function(x):\n    pass\n\n"
                                 "on frame(f):\n    pass\n"));
  put("", "n = 0");  // "": the hook's body, wherever the hook stands
  GPS_CHECK(text.ends_with("on frame(f):\n    n = 0\n"));
  put("/hooks/2/body", "return x");
  GPS_CHECK(Contains(text, "def my_function(x):\n    return x\n"));
  put("/hooks/2/body", "p.r");  // it is given the pixel: no loop around it
  put("/hooks/2/body", "p.g");
  GPS_CHECK(
      Contains(text, "(x, p):\n    p.g = 0\n    p.r = 0\n    return x\n"));
  {
    const std::string one = "def d(x):\n    pass\n\non frame(f):\n    pass\n";
    s = gps::forge::PutWord(blocks(one), "/hooks/0/body", 0, entry("p.r"));
    GPS_CHECK(s.script.starts_with("def d(p):\n    p.r = 0\n"));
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
  GPS_CHECK_EQ(text, std::string("count_2 = 0\n\non frame(f):\n    n = 0\n"));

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
  return gps::testing::Finish("edit_test");
}
