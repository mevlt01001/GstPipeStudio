// diagram_test.cc – doc.diagram: a document's boxes, their pad rows, and where
// they go.
// SPDX-License-Identifier: MIT
#include "doc/diagram/diagram.h"

#include <cstdio>
#include <map>
#include <string>

#include "model/catalog/catalog.h"
#include "model/graph/graph.h"
#include "testing/check.h"

using gps::model::Graph;

int main() {
  Graph g;
  g.Add(Graph::Element{"src", "videotestsrc", "", {}, {}, {}});
  g.Add(Graph::Element{"sink", "fakesink", "", {}, {}, {}});
  g.Add(Graph::Template{"cam#1", {{"template", "cam"}}});
  Graph::Link l;
  l.src = {"src", "src", -1};
  l.sink = {"sink", "sink"};
  g.Add(l);
  gps::model::PadTemplateInfo out;
  out.name = "src";
  out.is_src = true;

  std::puts("-- the boxes: elements, then references; a linked pad is drawn");
  const auto boxes = gps::doc::BoxesOf(g, {{"src", {out}}});
  GPS_CHECK(boxes.size() == 3 && boxes[0].id == "src" &&
            boxes[1].id == "sink" && boxes[2].id == "cam#1");
  GPS_CHECK(boxes[0].pads.size() == 1);  // its own, not added twice
  GPS_CHECK(boxes[1].pads.size() == 1 && boxes[1].pads[0].name == "sink" &&
            !boxes[1].pads[0].is_src);  // only the link names it
  GPS_CHECK(boxes[2].pads.empty());

  std::puts("-- where they go: the linked one to the right");
  const auto placed = gps::doc::Placement(g, {{"src", {300, 40}}});
  GPS_CHECK(placed.size() == 3 && placed.at("sink").x > placed.at("src").x);
  GPS_CHECK(placed.at("sink").x >= 300);  // past the measured width
  const auto again = gps::doc::Placement(g, {{"src", {300, 40}}});
  GPS_CHECK(again.at("cam#1").x == placed.at("cam#1").x &&
            again.at("cam#1").y == placed.at("cam#1").y);  // the same again
  return gps::testing::Finish("diagram_test");
}
