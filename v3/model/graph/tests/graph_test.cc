// graph_test.cc – the names new elements get; which template copies are
// references.
// SPDX-License-Identifier: MIT
#include "model/graph/graph.h"

#include "testing/check.h"

using namespace gps::model;

int main() {
  ElementNames fresh;
  CHECK_EQ(fresh.fresh("videotestsrc"), std::string("videotestsrc_0"));
  CHECK_EQ(fresh.fresh("nv.odd-name"), std::string("nv_odd_name_1"));
  CHECK_EQ(fresh.next(), 2);

  Graph doc;
  doc.setHeader({"p", false, 4, 0});
  doc.add(Graph::Element{"tee_5", "tee", "", {}, {}, {}});
  ElementNames more(
      doc);  // from the document's number on, never one of its names
  CHECK_EQ(more.fresh("tee"), std::string("tee_4"));
  CHECK_EQ(more.fresh("tee"), std::string("tee_6"));

  CHECK_EQ(suffixOf("avidemux_12"), 12);
  for (const char* none : {"avidemux", "a_", "a_1x", "a_123456789"})
    CHECK_EQ(suffixOf(none), -1);

  Graph copies;
  copies.add(Graph::Element{"q_0", "queue", "in#1", {}, {}, {}});
  copies.add(
      Graph::Template{"in#1", {{"template", "in"}, {"parent", "out#1"}}});
  copies.add(Graph::Template{"out#1", {{"template", "out"}}});
  copies.add(Graph::Template{"cam#1", {{"template", "cam"}}});
  CHECK(copies.holds("in#1") && copies.holds("out#1") &&
        !copies.holds("cam#1"));
  for (const auto& t : copies.templates())
    CHECK_EQ(copies.isReference(t), t.id == "cam#1");
  copies.elements().clear();
  CHECK(!copies.holds("in#1") &&
        !copies.isReference(
            copies.templates()[0]));  // inside another: never a reference
  return gps::testing::finish("graph_test");
}
