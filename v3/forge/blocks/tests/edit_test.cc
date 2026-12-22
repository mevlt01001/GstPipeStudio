// edit_test.cc – blocks put, taken, moved and changed, read back as a script.
// SPDX-License-Identifier: MIT
#include "forge/blocks/edit.h"

#include <cstdio>
#include <string>

#include "forge/blocks/blocks.h"
#include "forge/spec/spec.h"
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
  return gps::testing::Finish("edit_test");
}
