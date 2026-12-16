// graph_test.cc – the names new elements get; which template copies are
// references.
// SPDX-License-Identifier: MIT
#include "model/graph/graph.h"

#include "testing/check.h"

using gps::model::ElementNames;
using gps::model::Graph;
using gps::model::SuffixOf;

int main() {
  ElementNames fresh;
  GPS_CHECK_EQ(fresh.fresh("videotestsrc"), std::string("videotestsrc_0"));
  GPS_CHECK_EQ(fresh.fresh("nv.odd-name"), std::string("nv_odd_name_1"));
  GPS_CHECK_EQ(fresh.next(), 2);

  Graph doc;
  doc.SetHeader({"p", false, 4, 0});
  doc.add(Graph::Element{"tee_5", "tee", "", {}, {}, {}});
  ElementNames more(
      doc);  // from the document's number on, never one of its names
  GPS_CHECK_EQ(more.fresh("tee"), std::string("tee_4"));
  GPS_CHECK_EQ(more.fresh("tee"), std::string("tee_6"));

  GPS_CHECK_EQ(SuffixOf("avidemux_12"), 12);
  for (const char* none : {"avidemux", "a_", "a_1x", "a_123456789"}) {
    GPS_CHECK_EQ(SuffixOf(none), -1);
  }

  Graph copies;
  copies.add(Graph::Element{"q_0", "queue", "in#1", {}, {}, {}});
  copies.add(
      Graph::Template{"in#1", {{"template", "in"}, {"parent", "out#1"}}});
  copies.add(Graph::Template{"out#1", {{"template", "out"}}});
  copies.add(Graph::Template{"cam#1", {{"template", "cam"}}});
  GPS_CHECK(copies.holds("in#1") && copies.holds("out#1") &&
            !copies.holds("cam#1"));
  for (const auto& t : copies.templates()) {
    GPS_CHECK_EQ(copies.IsReference(t), t.id == "cam#1");
  }
  copies.elements().clear();
  GPS_CHECK(!copies.holds("in#1") &&
            !copies.IsReference(
                copies.templates()[0]));  // inside another: never a reference
  return gps::testing::finish("graph_test");
}
