// routing_test.cc – straight, with corners, round a box, back to a row below,
// side by side; and in a laid out graph no link through a box.
// SPDX-License-Identifier: MIT
#include "routing/routing.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "layoutengine/layoutengine.h"
#include "testing/check.h"

using gps::routing::MiddleOf;
using gps::routing::Point;
using gps::routing::Rect;
using gps::routing::Way;
using gps::routing::Ways;

namespace {

bool Square(const Way& way) {  // each piece level or upright
  for (std::size_t i = 1; i < way.size(); ++i) {
    if (way[i - 1].x != way[i].x && way[i - 1].y != way[i].y) return false;
  }
  return way.size() > 1;
}

bool Through(const Way& way, const Rect& r) {
  for (std::size_t i = 1; i < way.size(); ++i) {
    const auto [left, right] = std::minmax({way[i - 1].x, way[i].x});
    const auto [top, bottom] = std::minmax({way[i - 1].y, way[i].y});
    if (left < r.x + r.width && right > r.x && top < r.y + r.height &&
        bottom > r.y) {
      return true;
    }
  }
  return false;
}

}  // namespace

int main() {
  const Rect a{0, 0, 100, 60};
  const Rect b{200, 0, 100, 60};

  std::puts("-- two at one height: straight");
  auto ways = Ways({a, b}, {{{100, 50}, {200, 50}}});
  GPS_CHECK(ways.size() == 1 && ways[0].size() == 2);
  GPS_CHECK(MiddleOf(ways[0]).x == 150 && MiddleOf(ways[0]).y == 50);

  std::puts("-- one lower: two corners, half way");
  const Rect low{200, 100, 100, 60};
  ways = Ways({a, low}, {{{100, 50}, {200, 150}}});
  GPS_CHECK(ways[0].size() == 4 && Square(ways[0]) && ways[0][1].x == 150);

  std::puts("-- a box between: round it");
  const Rect far{400, 0, 100, 60};
  ways = Ways({a, b, far}, {{{100, 50}, {400, 50}}});
  GPS_CHECK(Square(ways[0]) && !Through(ways[0], b) && ways[0].size() == 6);

  std::puts("-- a box in the row below: between the rows, into its left side");
  const Rect below{0, 124, 100, 60};
  ways = Ways({a, b, below}, {{{300, 50}, {0, 174}}});
  GPS_CHECK(ways[0].size() == 6 && Square(ways[0]) && ways[0][2].y == 92);
  GPS_CHECK(!Through(ways[0], b) && !Through(ways[0], below));
  GPS_CHECK(MiddleOf(ways[0]).y == 92);

  std::puts("-- two that go the same way: side by side, not on one another");
  const Rect below2{0, 300, 100, 60};
  ways = Ways({a, low, below, below2},
              {{{100, 50}, {0, 174}}, {{100, 30}, {0, 350}}});
  bool together = false;
  for (std::size_t i = 1; i < ways[0].size(); ++i) {
    for (std::size_t j = 1; j < ways[1].size(); ++j) {
      const Point& p = ways[0][i - 1];
      const Point& q = ways[1][j - 1];
      if (p.x == ways[0][i].x && q.x == ways[1][j].x && p.x == q.x &&
          std::min(std::max(p.y, ways[0][i].y), std::max(q.y, ways[1][j].y)) >
              std::max(std::min(p.y, ways[0][i].y),
                       std::min(q.y, ways[1][j].y))) {
        together = true;
      }
    }
  }
  GPS_CHECK(!together);

  std::puts("-- the branches of one pad: a tree, they part at one line");
  const Rect low2{200, 200, 100, 60};
  ways = Ways({a, b, low, low2}, {{{100, 50}, {200, 50}},
                                  {{100, 50}, {200, 150}},
                                  {{100, 50}, {200, 250}}});
  GPS_CHECK(ways[0].size() == 2 && ways[1].size() == 4 && ways[2].size() == 4);
  GPS_CHECK(ways[1][1].x == 150 && ways[2][1].x == 150);

  std::puts("-- nothing to go round, nothing to join, boxes on one another");
  GPS_CHECK(Ways({}, {}).empty());
  ways = Ways({}, {{{100, 50}, {0, 50}}});
  GPS_CHECK(ways.size() == 1 && ways[0].size() >= 2);
  ways = Ways({a, a}, {{{100, 50}, {0, 50}}});
  GPS_CHECK(ways.size() == 1 && Square(ways[0]));

  std::puts("-- laid out graphs: from side to side, no link through a box");
  std::mt19937 random(11);
  const auto upto = [&random](int n) {
    return static_cast<int>(random() % static_cast<unsigned>(n));
  };
  int through = 0;
  int crooked = 0;
  for (int turn = 0; turn < 150; ++turn) {
    std::vector<gps::layoutengine::Box> boxes;
    const int n = 2 + upto(12);
    for (int i = 0; i < n; ++i) {
      boxes.push_back({std::to_string(i), 100, 80});
    }
    std::vector<gps::layoutengine::Edge> edges;
    for (int i = 1; i < n; ++i) {  // all hang together, no loop
      const int from = upto(i);
      edges.push_back({std::to_string(from), std::to_string(i), 50, 50});
      if (i > 2 && upto(3) == 0) {
        edges.push_back({std::to_string(upto(i)), std::to_string(i), 70, 70});
      }
    }
    const auto at = gps::layoutengine::LayOut(boxes, edges, turn % 2 ? 700 : 0);
    std::vector<Rect> rects;
    for (const auto& box : boxes) {
      rects.push_back({at.at(box.id).x, at.at(box.id).y, 100, 80});
    }
    std::vector<gps::routing::Link> links;
    for (const auto& e : edges) {
      links.push_back({{at.at(e.from).x + 100, at.at(e.from).y + e.from_y},
                       {at.at(e.to).x, at.at(e.to).y + e.to_y}});
    }
    for (const Way& way : Ways(rects, links)) {
      if (!Square(way)) ++crooked;
      for (const Rect& r : rects) through += Through(way, r) ? 1 : 0;
    }
  }
  GPS_CHECK(crooked == 0);
  GPS_CHECK(through == 0);
  return gps::testing::Finish("routing_test");
}
