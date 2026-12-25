// arrangement_test.cc – doc.arrangement: the layout's places until a box is
// moved, then the user's; undone in order, forgotten on a word.
// SPDX-License-Identifier: MIT
#include "doc/arrangement/arrangement.h"

#include <cstdio>
#include <string>

#include "doc/diagram/diagram.h"
#include "layoutengine/layoutengine.h"
#include "model/graph/graph.h"
#include "testing/check.h"

using gps::doc::Arrangement;
using gps::doc::Places;
using gps::model::Graph;

namespace {

Graph With(int boxes) {
  Graph g;
  for (int i = 0; i < boxes; ++i) {
    g.Add(Graph::Element{"e" + std::to_string(i), "queue", "", {}, {}, {}});
    if (i > 0) {
      g.Add(Graph::Link{{"e" + std::to_string(i - 1), "src", -1},
                        {"e" + std::to_string(i), "sink"},
                        "",
                        {}});
    }
  }
  return g;
}

bool Same(const Places& a, const Places& b) {
  if (a.size() != b.size()) return false;
  for (const auto& [id, at] : a) {
    const auto it = b.find(id);
    if (it == b.end() || it->second.x != at.x || it->second.y != at.y) {
      return false;
    }
  }
  return true;
}

}  // namespace

int main() {
  const Graph three = With(3);
  const Graph four = With(4);

  std::puts("-- nothing moved: the layout's places");
  Arrangement a;
  const Places laid = a.Place(three, {});
  GPS_CHECK(Same(laid, gps::doc::Placement(three, {})) && !a.ByHand());
  GPS_CHECK(!a.CanUndo(1) && !a.CanRedo(1));

  std::puts("-- one moved: the others stay, also when one more comes");
  a.Move(1, {"e1", "nobody"}, 10, 200);
  Places at = a.Place(three, {});
  GPS_CHECK(a.ByHand() && at.at("e1").x == laid.at("e1").x + 10 &&
            at.at("e1").y == laid.at("e1").y + 200 &&
            at.at("e2").x == laid.at("e2").x);
  const Places moved = at;
  at = a.Place(four, {});
  GPS_CHECK(at.size() == 4 && at.at("e1").y == moved.at("e1").y &&
            at.at("e2").x == moved.at("e2").x && at.at("e3").x > at.at("e2").x);
  const double e3 = at.at("e3").x;
  a.Place(three, {});  // gone, and back: where it was
  GPS_CHECK(a.Place(four, {}).at("e3").x == e3);

  std::puts("-- a new one where it was dropped, once");
  a.PutNext(gps::layoutengine::Placed{1000, 2000});
  at = a.Place(With(5), {});
  GPS_CHECK(at.at("e4").x == 1000 - gps::doc::kUnmeasuredWidth / 2 &&
            at.at("e4").y == 2000 - gps::doc::kUnmeasuredHeight / 2);
  GPS_CHECK(a.Place(With(6), {}).at("e5").y != at.at("e4").y - 1);
  GPS_CHECK(a.Place(With(6), {}).at("e5").x > at.at("e4").x);

  std::puts("-- one put between two: what is behind it steps aside, and back");
  a.Clear();
  Graph more = With(4);  // and one that stands alone, far below
  more.Add(Graph::Element{"alone", "queue", "", {}, {}, {}});
  a.Place(more, {});
  a.Move(1, {"e0", "e1", "e2", "e3"}, 0, 50);
  const Places row = a.Place(more, {});
  Graph between;
  for (const auto& e : more.elements()) between.Add(e);
  between.Add(Graph::Element{"new", "queue", "", {}, {}, {}});
  for (Graph::Link l : more.links()) {
    if (l.src.element == "e1") {
      between.Add(Graph::Link{{"new", "src", -1}, l.sink, "", {}});
      l.sink = {"new", "sink"};
    }
    between.Add(l);
  }
  at = a.Place(between, {});
  const double one =
      gps::doc::kUnmeasuredWidth + gps::layoutengine::kBetweenLayers;
  GPS_CHECK_EQ(at.at("new").x, row.at("e1").x + one);
  GPS_CHECK_EQ(at.at("new").y, row.at("e1").y);
  GPS_CHECK_EQ(at.at("e2").x, row.at("e2").x + one);
  GPS_CHECK_EQ(at.at("e3").x, row.at("e3").x + one);
  GPS_CHECK(at.at("e0").x == row.at("e0").x && at.at("e1").x == row.at("e1").x);
  GPS_CHECK(at.at("alone").x == row.at("alone").x);
  GPS_CHECK(Same(a.Place(between, {}), at));  // once
  GPS_CHECK(Same(a.Place(more, {}), row));    // undone
  GPS_CHECK(Same(a.Place(between, {}), at));  // and done again
  a.Move(2, {"e3"}, 0, 30);  // the user has a place of their own for it
  at = a.Place(more, {});
  GPS_CHECK(at.at("e3").x == row.at("e3").x + one &&
            at.at("e2").x == row.at("e2").x + one);

  std::puts("-- undone in the state it was made in, and redone");
  a.Clear();
  a.Place(three, {});
  a.Move(1, {"e0"}, 5, 0);
  a.Move(2, {"e0"}, 5, 0);  // the document changed in between
  GPS_CHECK(a.CanUndo(2) && !a.CanUndo(1) && !a.CanRedo(2));
  a.Undo();
  GPS_CHECK(!a.CanUndo(2) && a.CanUndo(1) && a.CanRedo(2));
  GPS_CHECK(a.Place(three, {}).at("e0").x == laid.at("e0").x + 5);
  a.Undo();
  GPS_CHECK(!a.ByHand() && Same(a.Place(three, {}), laid) && a.CanRedo(1));
  a.Undo();  // nothing
  a.Redo();
  GPS_CHECK(a.Place(three, {}).at("e0").x == laid.at("e0").x + 5);
  a.Edited();
  GPS_CHECK(!a.CanRedo(2));
  a.Redo();  // nothing

  std::puts("-- laid out again: a step too");
  a.LayOut(3);
  GPS_CHECK(!a.ByHand() && Same(a.Place(three, {}), laid) && a.CanUndo(3));
  a.Undo();
  GPS_CHECK(a.ByHand());
  a.Clear();
  GPS_CHECK(!a.ByHand() && !a.CanUndo(1));
  a.LayOut(4);  // nothing was moved: no step
  GPS_CHECK(!a.CanUndo(4));
  a.PutNext(gps::layoutengine::Placed{9, 9});  // nor is a place given
  GPS_CHECK(Same(a.Place(three, {}), laid));
  return gps::testing::Finish("arrangement_test");
}
