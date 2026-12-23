// timeline_test.cc – doc.timeline: what a save did, in words, and the versions
// of a file with it.
// SPDX-License-Identifier: MIT
#include "doc/timeline/timeline.h"

#include <cstdio>
#include <string>

#include "doc/conffile/conffile.h"
#include "doc/versions/versions.h"
#include "model/graph/graph.h"
#include "os/files/files.h"
#include "testing/check.h"

using gps::doc::Difference;
using gps::model::Graph;

namespace {

Graph With(int queues) {
  Graph g;
  g.Add(Graph::Element{"src", "videotestsrc", "", {}, {}, {}});
  for (int i = 0; i < queues; ++i) {
    g.Add(Graph::Element{"q" + std::to_string(i), "queue", "", {}, {}, {}});
  }
  return g;
}

}  // namespace

int main() {
  std::puts("-- boxes that came, went or were set");
  GPS_CHECK_EQ(Difference(With(1), With(1)),
               std::string("no change on the canvas"));
  GPS_CHECK_EQ(Difference(With(1), With(2)), std::string("added q1"));
  GPS_CHECK_EQ(Difference(With(5), With(0)),
               std::string("removed q0, q1, q2 and 2 more"));
  Graph set = With(2);
  set.elements()[1].props["leaky"] = "2";
  GPS_CHECK_EQ(Difference(With(1), set), std::string("added q1; changed q0"));

  std::puts("-- links alone; a template's parameters; exposed ones");
  Graph linked = With(1);
  linked.Add(Graph::Link{{"src", "src", -1}, {"q0", "sink"}, "", {}});
  GPS_CHECK_EQ(Difference(With(1), linked), std::string("changed the links"));
  Graph cam = With(0);
  cam.Add(Graph::Template{"cam#1", {{"template", "cam"}}});
  Graph wide = With(0);
  wide.Add(Graph::Template{"cam#1", {{"template", "cam"}, {"prop.wide", "1"}}});
  GPS_CHECK_EQ(Difference(With(0), cam), std::string("added cam#1"));
  GPS_CHECK_EQ(Difference(cam, wide), std::string("changed cam#1"));
  Graph open = With(1);
  open.Add(Graph::Expose{"leak", "q0", "leaky"});
  GPS_CHECK_EQ(Difference(With(1), open),
               std::string("changed the parameters"));

  std::puts("-- a file's versions: each with what came next");
  const gps::os::TempFolder tmp("gps-timeline");
  const std::string file = tmp.path() + "/a.conf";
  GPS_CHECK(gps::doc::Timeline(file).empty());
  for (const std::string& text :
       {gps::doc::WriteConf(With(0)), std::string("no conf"),
        gps::doc::WriteConf(With(1)), gps::doc::WriteConf(With(2))}) {
    GPS_CHECK(!gps::doc::KeepVersion(file, text));
    GPS_CHECK(!gps::os::WriteFileAtomic(file, text));
  }
  const auto all = gps::doc::Timeline(file);
  GPS_CHECK_EQ(all.size(), 3U);
  if (all.size() == 3) {
    GPS_CHECK_EQ(all[0].then, std::string("added q1"));
    GPS_CHECK_EQ(all[1].then, std::string("this version cannot be read"));
    GPS_CHECK_EQ(all[2].then, std::string("what came next cannot be read"));
    GPS_CHECK(all[0].version.path != all[1].version.path);
  }
  return gps::testing::Finish("timeline_test");
}
