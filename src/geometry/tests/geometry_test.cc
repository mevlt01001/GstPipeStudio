// geometry_test.cc – geometry: the kept boxes stay; a new one goes beside what
// it is linked to, never on another.
// SPDX-License-Identifier: MIT
#include "geometry/geometry.h"

#include <cstdio>
#include <map>
#include <vector>

#include "layoutengine/layoutengine.h"
#include "testing/check.h"

using gps::geometry::FillIn;
using gps::layoutengine::Box;
using gps::layoutengine::Edge;
using gps::layoutengine::Placed;

int main() {
  const std::vector<Box> boxes = {
      {"a", 100, 50}, {"b", 100, 50}, {"c", 100, 50}, {"d", 100, 50}};

  std::puts("-- kept ones stay; a linked one goes to the right, or the left");
  const std::vector<Edge> chain = {{"a", "b"}, {"c", "a"}};
  auto at = FillIn(boxes, chain, {{"a", {500, 80}}, {"gone", {0, 0}}});
  GPS_CHECK(at.size() == 4 && at["a"].x == 500 && at["a"].y == 80);
  GPS_CHECK(at["b"].x >= 600 && at["b"].y == 80);
  GPS_CHECK(at["c"].x + 100 <= 500 && at["c"].y == 80);

  std::puts("-- one that is linked to nothing goes below");
  GPS_CHECK(at["d"].y >= 130);

  std::puts("-- never on another");
  const std::vector<Edge> fan = {{"a", "b"}, {"a", "c"}, {"a", "d"}};
  at = FillIn(boxes, fan, {{"a", {0, 0}}});
  for (const Box& one : boxes) {
    for (const Box& two : boxes) {
      if (one.id >= two.id) continue;
      const Placed p = at[one.id];
      const Placed q = at[two.id];
      GPS_CHECK(p.x + 100 <= q.x || q.x + 100 <= p.x || p.y + 50 <= q.y ||
                q.y + 50 <= p.y);
    }
  }

  std::puts("-- in a branch: on the branch's height");
  at = FillIn(boxes, {{"a", "b"}, {"a", "d"}, {"d", "c"}},
              {{"a", {0, 0}}, {"b", {200, 0}}, {"c", {600, 200}}});
  GPS_CHECK(at["d"].y == 200 && at["d"].x >= 100 && at["d"].x + 100 <= 600);

  std::puts("-- nothing kept: a chain from the corner; a loop ends");
  at = FillIn(boxes, {{"a", "b"}, {"b", "a"}}, {});
  GPS_CHECK(at.size() == 4 && at["a"].x == 0 && at["b"].x >= 100);
  return gps::testing::Finish("geometry_test");
}
