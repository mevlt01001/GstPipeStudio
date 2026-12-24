// lookup_test.cc – a box is found by its name, its factory, its template and
// what was set in it.
// SPDX-License-Identifier: MIT
#include "doc/lookup/lookup.h"

#include <string>
#include <string_view>

#include "model/graph/graph.h"
#include "testing/check.h"

using gps::model::Graph;

namespace {

std::string Found(const Graph& graph, std::string_view typed) {
  std::string all;
  for (const std::string& box : gps::doc::LookUp(graph, typed)) {
    all += (all.empty() ? "" : " ") + box;
  }
  return all;
}

}  // namespace

int main() {
  Graph g;
  g.Add(Graph::Element{
      "door", "filesrc", "", {{"location", "/video/Front-Door.mp4"}}, {}, {}});
  g.Add(Graph::Element{"small", "videoscale", "", {}, {}, {}});
  g.Add(Graph::Element{"small_2", "videoscale", "", {}, {}, {}});
  g.Add(Graph::Template{"cam#1", {{"template", "camera"}, {"prop.fps", "25"}}});

  GPS_CHECK_EQ(Found(g, "small"), "small small_2");
  GPS_CHECK_EQ(Found(g, "VIDEOSCALE"), "small small_2");
  GPS_CHECK_EQ(Found(g, "front-door"), "door");
  GPS_CHECK_EQ(Found(g, "camera"), "cam#1");
  GPS_CHECK_EQ(Found(g, "template"), "cam#1");
  GPS_CHECK_EQ(Found(g, "fps 25"), "cam#1");
  GPS_CHECK_EQ(Found(g, "nothing such"), "");
  GPS_CHECK_EQ(Found(g, "  "), "");
  return gps::testing::Finish("lookup_test");
}
