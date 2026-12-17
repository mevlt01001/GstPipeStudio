// layout_test.cc – a chain, a branch, a join, a box with no link, a loop, and
// the same places for the same input.
// SPDX-License-Identifier: MIT
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "layoutengine/layoutengine.h"
#include "testing/check.h"

using gps::layoutengine::Box;
using gps::layoutengine::Edge;
using gps::layoutengine::LayOut;
using gps::layoutengine::Placed;

namespace {

std::vector<Box> Boxes(const std::vector<std::string>& ids) {
  std::vector<Box> boxes;
  for (const auto& id : ids) boxes.push_back({id, 100, 50});
  return boxes;
}

}  // namespace

int main() {
  std::puts("-- a chain: one row, left to right");
  auto p = LayOut(Boxes({"c", "b", "a"}), {{"a", "b"}, {"b", "c"}});
  GPS_CHECK(p.size() == 3);
  GPS_CHECK(p["a"].x == 0 && p["b"].x == 170 && p["c"].x == 340);
  GPS_CHECK(p["a"].y == p["b"].y && p["b"].y == p["c"].y);

  std::puts("-- a branch, then a join: one layer each, stacked, centred");
  const std::vector<Edge> diamond = {{"src", "tee"},
                                     {"tee", "q1"},
                                     {"tee", "q2"},
                                     {"q1", "mix"},
                                     {"q2", "mix"}};
  p = LayOut(Boxes({"src", "tee", "q1", "q2", "mix"}), diamond);
  GPS_CHECK(p["q1"].x == p["q2"].x && p["q1"].x > p["tee"].x);
  GPS_CHECK(p["q2"].y - p["q1"].y == 90);  // a box and the gap
  GPS_CHECK(p["mix"].x > p["q1"].x);
  GPS_CHECK(p["tee"].y == (p["q1"].y + p["q2"].y) / 2 &&
            p["mix"].y == p["tee"].y);

  std::puts("-- the longest path: a short cut does not pull a box left");
  p = LayOut(Boxes({"a", "b", "c"}), {{"a", "b"}, {"b", "c"}, {"a", "c"}});
  GPS_CHECK(p["c"].x == 340);

  std::puts("-- in a layer, a box goes by where it comes from");
  p = LayOut(Boxes({"s1", "s2", "k2", "k1"}), {{"s1", "k1"}, {"s2", "k2"}});
  GPS_CHECK(p["k1"].y < p["k2"].y);

  std::puts("-- no link, an unknown box, a loop: all placed");
  p = LayOut(Boxes({"alone", "a", "b"}),
             {{"a", "nowhere"}, {"a", "b"}, {"b", "a"}, {"a", "a"}});
  GPS_CHECK(p.size() == 3 && p.count("alone") && p.count("a") && p.count("b"));

  std::puts("-- wide boxes push the next layer");
  p = LayOut({{"w", 300, 50}, {"n", 100, 50}}, {{"w", "n"}});
  GPS_CHECK(p["n"].x == 370);

  std::puts("-- the same input, the same places; nothing in, nothing out");
  const auto once = LayOut(Boxes({"src", "tee", "q1", "q2", "mix"}), diamond);
  const auto again = LayOut(Boxes({"src", "tee", "q1", "q2", "mix"}), diamond);
  for (const auto& [id, at] : once) {
    GPS_CHECK(again.at(id).x == at.x && again.at(id).y == at.y);
  }
  GPS_CHECK(LayOut({}, {}).empty());
  return gps::testing::Finish("layout_test");
}
