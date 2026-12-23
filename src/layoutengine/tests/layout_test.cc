// layout_test.cc – chains, branches, joins, rows, boxes that hang together with
// nothing, loops, and whatever else is linked: no box on another.
// SPDX-License-Identifier: MIT
#include <cstdio>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "layoutengine/layoutengine.h"
#include "testing/check.h"

using gps::layoutengine::Box;
using gps::layoutengine::Edge;
using gps::layoutengine::kBetweenBoxes;
using gps::layoutengine::kBetweenLayers;
using gps::layoutengine::LayOut;
using gps::layoutengine::Placed;

namespace {

constexpr double kWidth = 100;
constexpr double kStep = kWidth + kBetweenLayers;

std::vector<Box> Boxes(const std::vector<std::string>& ids) {
  std::vector<Box> boxes;
  for (const auto& id : ids) boxes.push_back({id, kWidth, 50});
  return boxes;
}

std::vector<Box> Numbered(int count) {
  std::vector<std::string> ids;
  for (int i = 0; i < count; ++i) ids.push_back(std::to_string(i));
  return Boxes(ids);
}

std::vector<Edge> Chain(int count) {
  std::vector<Edge> edges;
  for (int i = 1; i < count; ++i) {
    edges.push_back({std::to_string(i - 1), std::to_string(i)});
  }
  return edges;
}

bool Overlap(const Box& a, Placed at_a, const Box& b, Placed at_b) {
  return at_a.x < at_b.x + b.width && at_b.x < at_a.x + a.width &&
         at_a.y < at_b.y + b.height && at_b.y < at_a.y + a.height;
}

}  // namespace

int main() {
  std::puts("-- a chain: one row, left to right");
  auto p = LayOut(Boxes({"c", "b", "a"}), {{"a", "b"}, {"b", "c"}});
  GPS_CHECK(p.size() == 3);
  GPS_CHECK(p["a"].x == 0 && p["b"].x == kStep && p["c"].x == 2 * kStep);
  GPS_CHECK(p["a"].y == p["b"].y && p["b"].y == p["c"].y);

  std::puts("-- a branch, then a join: one layer each, stacked, centred");
  const std::vector<Edge> diamond = {{"src", "tee"},
                                     {"tee", "q1"},
                                     {"tee", "q2"},
                                     {"q1", "mix"},
                                     {"q2", "mix"}};
  p = LayOut(Boxes({"src", "tee", "q1", "q2", "mix"}), diamond);
  GPS_CHECK(p["q1"].x == p["q2"].x && p["q1"].x > p["tee"].x);
  GPS_CHECK(p["q2"].y - p["q1"].y == 50 + kBetweenBoxes);
  GPS_CHECK(p["mix"].x > p["q1"].x);
  GPS_CHECK(p["tee"].y == (p["q1"].y + p["q2"].y) / 2 &&
            p["mix"].y == p["tee"].y);

  std::puts("-- the longest path: a short cut does not pull a box left");
  p = LayOut(Boxes({"a", "b", "c"}), {{"a", "b"}, {"b", "c"}, {"a", "c"}});
  GPS_CHECK(p["c"].x == 2 * kStep);

  std::puts("-- a second source stands right before what it leads to");
  p = LayOut(Boxes({"a", "b", "c", "mix", "logo"}),
             {{"a", "b"}, {"b", "c"}, {"c", "mix"}, {"logo", "mix"}});
  GPS_CHECK(p["logo"].x == p["c"].x && p["logo"].y != p["c"].y);

  std::puts("-- links are level where they meet the boxes, chains straight");
  p = LayOut({{"src", 100, 60},
              {"tee", 100, 100},
              {"a", 100, 60},
              {"b", 100, 60},
              {"a2", 100, 80}},
             {{"src", "tee", 50, 50},
              {"tee", "a", 50, 50},
              {"tee", "b", 70, 50},
              {"a", "a2", 50, 70}});
  GPS_CHECK(p["src"].y == p["tee"].y && p["a"].y + 50 == p["a2"].y + 70);
  GPS_CHECK(p["a"].y < p["b"].y);  // as the tee's pads are

  std::puts("-- a branch goes where it comes from: no links cross");
  p = LayOut(Boxes({"tee", "low", "high", "low2", "high2"}),
             {{"tee", "low", 40},
              {"tee", "high", 20},
              {"low", "low2"},
              {"high", "high2"}});
  GPS_CHECK(p["high"].y < p["low"].y && p["high2"].y < p["low2"].y);

  std::puts("-- what hangs together with nothing else: groups, in their order");
  p = LayOut(Boxes({"s1", "s2", "alone", "k2", "k1"}),
             {{"s1", "k1"}, {"s2", "k2"}});
  GPS_CHECK(p["s1"].y == p["k1"].y && p["s2"].y == p["k2"].y &&
            p["s1"].y < p["s2"].y && p["s2"].y < p["alone"].y);

  std::puts("-- no link, an unknown box, a loop: all placed");
  p = LayOut(Boxes({"alone", "a", "b"}),
             {{"a", "nowhere"}, {"a", "b"}, {"b", "a"}, {"a", "a"}});
  GPS_CHECK(p.size() == 3 && p.count("alone") && p.count("a") && p.count("b"));

  std::puts("-- wide boxes push the next layer");
  p = LayOut({{"w", 300, 50}, {"n", 100, 50}}, {{"w", "n"}});
  GPS_CHECK(p["n"].x == 300 + kBetweenLayers);

  std::puts("-- a width: a long chain goes on below, as words do");
  const double three = 3 * kWidth + 2 * kBetweenLayers;
  p = LayOut(Numbered(7), Chain(7), three);
  GPS_CHECK(p["0"].y == p["2"].y && p["3"].y == p["5"].y);
  GPS_CHECK(p["3"].y > p["2"].y + 50 && p["6"].y > p["5"].y + 50);
  GPS_CHECK(p["3"].x == 0 && p["6"].x == 0 && p["4"].x == kStep);
  const auto longer = LayOut(Numbered(8), Chain(8), three);
  for (const auto& [id, at] : p) {  // one more at the end moves none
    GPS_CHECK(longer.at(id).x == at.x && longer.at(id).y == at.y);
  }
  p = LayOut(Numbered(3), Chain(3), 10);  // narrower than one: one a row
  GPS_CHECK(p["0"].x == 0 && p["1"].x == 0 && p["2"].x == 0);

  std::puts("-- it breaks where one link goes on, not between the branches");
  p = LayOut(
      Boxes({"src", "tee", "a", "b", "a2", "b2"}),
      {{"src", "tee"}, {"tee", "a"}, {"tee", "b"}, {"a", "a2"}, {"b", "b2"}},
      three);
  GPS_CHECK(p["tee"].x == 0 && p["tee"].y > p["src"].y + 50 &&
            p["a2"].y == p["a"].y && p["b2"].y == p["b"].y);

  std::puts("-- the same input, the same places; nothing in, nothing out");
  const auto once = LayOut(Boxes({"src", "tee", "q1", "q2", "mix"}), diamond);
  const auto again = LayOut(Boxes({"src", "tee", "q1", "q2", "mix"}), diamond);
  for (const auto& [id, at] : once) {
    GPS_CHECK(again.at(id).x == at.x && again.at(id).y == at.y);
  }
  GPS_CHECK(LayOut({}, {}).empty());

  std::puts("-- however they are linked: every box placed, none on another");
  std::mt19937 random(7);
  const auto upto = [&random](int n) {
    return static_cast<int>(random() % static_cast<unsigned>(n));
  };
  int bad = 0;
  for (int turn = 0; turn < 300; ++turn) {
    std::vector<Box> boxes = Numbered(1 + upto(14));
    const int n = static_cast<int>(boxes.size());
    for (Box& b : boxes) {
      b.width = 60 + upto(200);
      b.height = 40 + 20 * upto(6);
    }
    std::vector<Edge> edges;
    for (int i = upto(2 * n); i > 0; --i) {
      edges.push_back({std::to_string(upto(n)), std::to_string(upto(n)),
                       10.0 * upto(4), 10.0 * upto(4)});
    }
    const auto at = LayOut(boxes, edges, turn % 3 ? 300.0 * (turn % 3) : 0);
    if (at.size() != boxes.size()) ++bad;
    for (std::size_t i = 0; i < boxes.size(); ++i) {
      for (std::size_t j = i + 1; j < boxes.size(); ++j) {
        if (Overlap(boxes[i], at.at(boxes[i].id), boxes[j],
                    at.at(boxes[j].id))) {
          ++bad;
        }
      }
    }
  }
  GPS_CHECK(bad == 0);
  return gps::testing::Finish("layout_test");
}
