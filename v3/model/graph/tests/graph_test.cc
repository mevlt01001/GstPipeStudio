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
  GPS_CHECK_EQ(fresh.Fresh("videotestsrc"), std::string("videotestsrc_0"));
  GPS_CHECK_EQ(fresh.Fresh("nv.odd-name"), std::string("nv_odd_name_1"));
  GPS_CHECK_EQ(fresh.next(), 2);

  Graph doc;
  doc.SetHeader({"p", false, 4, 0});
  doc.Add(Graph::Element{"tee_5", "tee", "", {}, {}, {}});
  ElementNames more(
      doc);  // from the document's number on, never one of its names
  GPS_CHECK_EQ(more.Fresh("tee"), std::string("tee_4"));
  GPS_CHECK_EQ(more.Fresh("tee"), std::string("tee_6"));

  GPS_CHECK_EQ(SuffixOf("avidemux_12"), 12);
  for (const char* none : {"avidemux", "a_", "a_1x", "a_123456789"}) {
    GPS_CHECK_EQ(SuffixOf(none), -1);
  }

  Graph copies;
  copies.Add(Graph::Element{"q_0", "queue", "in#1", {}, {}, {}});
  copies.Add(
      Graph::Template{"in#1", {{"template", "in"}, {"parent", "out#1"}}});
  copies.Add(Graph::Template{"out#1", {{"template", "out"}}});
  copies.Add(Graph::Template{"cam#1", {{"template", "cam"}}});
  GPS_CHECK(copies.Holds("in#1") && copies.Holds("out#1") &&
            !copies.Holds("cam#1"));
  for (const auto& t : copies.templates()) {
    GPS_CHECK_EQ(copies.IsReference(t), t.id == "cam#1");
  }
  copies.elements().clear();
  GPS_CHECK(!copies.Holds("in#1") &&
            !copies.IsReference(
                copies.templates()[0]));  // inside another: never a reference
  return gps::testing::Finish("graph_test");
}
