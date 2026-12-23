// way_test.cc – a buffer's way, told for each kind and each line.
// SPDX-License-Identifier: MIT
#include "forge/way/way.h"

#include <cstdio>
#include <string>
#include <vector>

#include "forge/script/tests/altered.h"
#include "forge/spec/spec.h"
#include "testing/check.h"

using gps::forge::Archetype;
using gps::forge::Starter;
using gps::forge::WayOf;
using gps::forge::WayStep;

namespace {

std::string Told(const std::vector<WayStep>& steps) {
  std::string out;
  for (const WayStep& s : steps) {
    out += std::string(static_cast<size_t>(s.depth) * 2, ' ') + s.title +
           (s.about.empty() ? "" : " | " + s.about) +
           (s.line ? " @" + std::to_string(s.line) : "") + "\n";
  }
  return out;
}

}  // namespace

int main() {
  std::puts("-- a video filter, line by line");
  gps::forge::Spec tint = Starter("tint", "Tint", Archetype::kVideoFilter);
  tint.ports[0].caps_detail = "RGBA";
  GPS_CHECK_EQ(
      Told(WayOf(tint,
                 "on frame(f):\n"
                 "    # warmer\n"
                 "    for p in f.pixels():  # all\n"
                 "        p.r = p.r + 1\n"
                 "    n = 0\n"
                 "    if n > 2:\n"
                 "        log(\"a # b:\", n)\n"
                 "    elif n > 1:\n"
                 "        return\n"
                 "    else:\n"
                 "        n += 1\n"
                 "    cpp:\n"
                 "        f.height();\n")),
      std::string("Comes in at sink | RGBA, agreed with the element before\n"
                  "Opened for writing | done for you, the same in every one of "
                  "its kind\n"
                  "For each pixel | width × height times @3\n"
                  "  The pixel's red changes | p.r = p.r + 1 @4\n"
                  "n is set | n = 0 @5\n"
                  "If n > 2 @6\n"
                  "  A line goes to the log | log(\"a # b:\", n) @7\n"
                  "If n > 1 | and none of those above @8\n"
                  "  The work ends here @9\n"
                  "Otherwise @6\n"
                  "  n changes | n += 1 @11\n"
                  "Your C++ runs | f.height(); @12\n"
                  "Goes out at src | the same one, changed\n"));

  std::puts("-- a function's steps are told where it is called");
  const std::string own = Told(WayOf(tint,
                                     "def dim(p):\n    p.r = 0\n    return\n"
                                     "def again():\n    again()\n"
                                     "on frame(f):\n    for p in f.pixels():\n"
                                     "        dim(p)\n    again()\n"));
  GPS_CHECK(gps::testing::Contains(own,
                                   "  Your dim runs | dim(p) @8\n"
                                   "    The pixel's red changes | p.r = 0 @2\n"
                                   "    Back from there @3\n"
                                   "Your again runs | again() @9\n"
                                   "  again() @5\n"));

  std::puts("-- what a detector found, and only its pixels");
  const std::string found =
      Told(WayOf(tint,
                 "def hide(o):\n    for p in o.pixels():\n        p.r = 0\n\n"
                 "on frame(f):\n    for o in f.objects():\n        hide(o)\n"
                 "    for p in f.pixels():\n        p.g = 0\n"));
  GPS_CHECK(gps::testing::Contains(
      found,
      "For each object found | by a detector before this element @6\n"
      "  Your hide runs | hide(o) @7\n"
      "    For each pixel of the object | those of its place only @2\n"));
  GPS_CHECK(gps::testing::Contains(found, "\nFor each pixel | width"));

  const std::string listed =
      Told(WayOf(tint,
                 "seen = []\n\non frame(f):\n    seen.append(f.found)\n"
                 "    for one in seen:\n        f.pixel(one, 0).r = 255\n"
                 "    seen.pop(0)\n"));
  GPS_CHECK(gps::testing::Contains(listed, "A value is added to seen"));
  GPS_CHECK(
      gps::testing::Contains(listed,
                             "For each value of seen | one after the other @5\n"
                             "  One pixel's red changes"));
  GPS_CHECK(gps::testing::Contains(listed, "A value is taken out of seen"));

  std::puts("-- the other kinds begin and end their own way");
  GPS_CHECK_EQ(
      Told(WayOf(Starter("s", "S", Archetype::kSource),
                 "on buffer(b):\n    while b.index < 1:\n        break\n"
                 "    stop\n")),
      std::string("GStreamer asks for a buffer | again and again, until the "
                  "stream ends\n"
                  "An empty buffer is made | all zeros\n"
                  "As long as b.index < 1 @2\n"
                  "  The loop is left @3\n"
                  "The stream ends | nothing is asked for again @4\n"
                  "Goes out at src\n"));
  const std::string sink = Told(
      WayOf(Starter("k", "K", Archetype::kSink), "on buffer(b):\n    pass\n"));
  GPS_CHECK(gps::testing::Contains(sink, "Ends here"));
  GPS_CHECK(!gps::testing::Contains(sink, "@"));

  std::puts("-- work written in C++ is one step; half a script says less");
  GPS_CHECK(gps::testing::Contains(Told(WayOf(tint, "")),
                                   "Your C++ runs | the work hole"));
  GPS_CHECK(WayOf(tint, "on frame(f):\n    for p in\n").size() >= 3U);

  std::puts("-- whatever is typed has a way, or none");
  for (unsigned seed = 0; seed < 2000; ++seed) {
    (void)WayOf(tint, gps::forge::Altered(seed));
  }
  return gps::testing::Finish("way_test");
}
