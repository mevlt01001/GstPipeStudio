// history_test.cc – add, undo, redo, the limit and the number of a state.
// SPDX-License-Identifier: MIT
#include "model/history/history.h"

#include <cstdint>
#include <cstdio>
#include <string>

#include "model/graph/graph.h"
#include "testing/check.h"

namespace model = gps::model;
using model::Graph;
using model::History;

namespace {

Graph With(const std::string& name) {
  Graph g;
  g.Add(Graph::Element{name, "fakesink", "", {}, {}, {}});
  return g;
}

std::string First(const History& h) {
  return h.now().elements().empty() ? "" : h.now().elements()[0].name;
}

}  // namespace

int main() {
  std::puts("-- add, undo, redo; a state keeps its number");
  History h(Graph{});
  const std::int64_t empty = h.at();
  GPS_CHECK(!h.CanUndo() && !h.CanRedo());
  h.Add(With("a"));
  const std::int64_t a = h.at();
  h.Add(With("b"));
  GPS_CHECK_EQ(First(h), "b");
  h.Undo();
  GPS_CHECK_EQ(First(h), "a");
  GPS_CHECK_EQ(h.at(), a);
  h.Undo();
  GPS_CHECK_EQ(First(h), "");
  GPS_CHECK_EQ(h.at(), empty);
  h.Undo();  // nothing more
  GPS_CHECK_EQ(h.at(), empty);
  h.Redo();
  GPS_CHECK_EQ(h.at(), a);
  GPS_CHECK(h.CanRedo());

  std::puts("-- adding forgets what could be redone; numbers are not reused");
  h.Add(With("c"));
  GPS_CHECK(!h.CanRedo());
  GPS_CHECK_EQ(First(h), "c");
  GPS_CHECK(h.at() != a && h.at() > a);

  std::puts("-- reset: one state, a new number");
  const std::int64_t c = h.at();
  h.Reset(With("d"));
  GPS_CHECK(!h.CanUndo() && !h.CanRedo());
  GPS_CHECK_EQ(First(h), "d");
  GPS_CHECK(h.at() > c);

  std::puts("-- at most kMaxUndos undos");
  History full(Graph{});
  for (int i = 0; i < History::kMaxUndos + 10; ++i) {
    full.Add(With("e" + std::to_string(i)));
  }
  int undos = 0;
  while (full.CanUndo()) {
    full.Undo();
    ++undos;
  }
  GPS_CHECK_EQ(undos, History::kMaxUndos);
  GPS_CHECK_EQ(First(full), "e9");
  return gps::testing::Finish("history_test");
}
