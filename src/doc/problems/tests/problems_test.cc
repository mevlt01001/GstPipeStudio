// problems_test.cc – reports as the engine gives them: each thing is told
// once, errors before what is only unfinished.
// SPDX-License-Identifier: MIT
#include "doc/problems/problems.h"

#include <cstdio>
#include <string>
#include <vector>

#include "doc/remedy/remedy.h"
#include "doc/session/session.h"
#include "engine/api/api.h"
#include "os/packages/packages.h"
#include "testing/check.h"

using gps::doc::Problem;
using gps::doc::Validation;
using gps::engine::PadReport;
using Status = gps::engine::Report::Status;
using gps::testing::Contains;

namespace {

PadReport Pad(const std::string& element, bool is_src, bool linked) {
  PadReport p;
  p.element = element;
  p.pad = p.identity = is_src ? "src" : "sink";
  p.is_src = is_src;
  p.linked = linked;
  p.temporary_end = is_src && !linked;
  return p;
}

// A picture into a sound element, as gps-check reports it: refused, told again
// as a diagnostic and in the message, and the time runs out for the sink.
Validation RefusedLink(const std::string& reason,
                       const std::vector<std::string>& between = {}) {
  Validation v;
  v.report.status = Status::kTimeout;
  v.report.message =
      "timed out: no buffer arrived within 10000 ms; refused link: scale.src "
      "-> volume.sink: " +
      reason;
  v.report.refused = {{{"scale", "src", -1}, {"volume", "sink"}, reason}};
  v.report.diagnostics = {
      {"scale", "src", "scale.src -> volume.sink: " + reason, true, between}};
  v.report.pads = {Pad("scale", true, false), Pad("volume", false, false)};
  return v;
}

}  // namespace

int main() {
  std::puts("-- a refused link is one problem, in the engine's words");
  const std::string words =
      "scale gives I420, but volume takes only RGB. Put videoconvert between "
      "them.";
  std::vector<Problem> p = ProblemsOf(RefusedLink(words, {"videoconvert"}));
  GPS_CHECK_EQ(p.size(), 1U);
  GPS_CHECK_EQ(p[0].element, "scale");
  GPS_CHECK_EQ(p[0].text, words);
  GPS_CHECK_EQ(p[0].Line(), words);  // it names the element itself
  GPS_CHECK(p[0].remedy &&
            WordOf(*p[0].remedy) == "Put videoconvert behind scale");
  GPS_CHECK_EQ(gps::doc::ErrorsIn(p), 1);
  p = ProblemsOf(RefusedLink("the sink pad is already linked"));
  GPS_CHECK_EQ(p.size(), 1U);
  GPS_CHECK_EQ(p[0].Line(),
               "scale: Cannot be linked to volume. The sink pad is already "
               "linked.");
  GPS_CHECK(!p[0].remedy);

  Validation at_once = RefusedLink(words, {"videoconvert"});
  at_once.report.status = Status::kError;  // the other links had settled
  at_once.report.message = words;
  p = ProblemsOf(at_once);
  GPS_CHECK(p.size() == 1 && p[0].element == "scale" && p[0].remedy);

  std::puts("-- formats that did not meet once it played: said at the link");
  Validation unmet;
  unmet.report.status = Status::kError;
  unmet.report.message = words;
  unmet.report.diagnostics = {{"scale", "src", words, true, {"videoconvert"}}};
  p = ProblemsOf(unmet);
  GPS_CHECK(p.size() == 1 && p[0].element == "scale" && p[0].text == words &&
            p[0].remedy);

  std::puts("-- what is not installed: each at its place, one command");
  const gps::os::Absent no_x264{"x264enc", "gstreamer1.0-plugins-ugly", "",
                                "x264enc is not installed.",
                                "sudo apt install gstreamer1.0-plugins-ugly"};
  const gps::os::Absent typo{"fakesnk", "", "fakesink", "There is no fakesnk.",
                             ""};
  Validation absent;
  absent.report.status = Status::kError;
  absent.report.message = gps::os::Say({no_x264, typo});
  absent.report.absent = {no_x264, typo};
  absent.report.diagnostics = {{"encoder", "", gps::os::Say({no_x264}), true},
                               {"end", "", gps::os::Say({typo}), true}};
  p = ProblemsOf(absent);
  GPS_CHECK(p.size() == 2 && p[0].element == "encoder" &&
            p[1].element == "end" && p[1].command.empty());
  GPS_CHECK(p[0].text.starts_with("x264enc is not"));  // the name as it is
  GPS_CHECK_EQ(p[0].command, "sudo apt install gstreamer1.0-plugins-ugly");

  std::puts("-- an element's error, not what it leaves without input");
  Validation v;
  v.report.status = Status::kError;
  v.report.error_element = "file";
  v.report.message = "Resource not found. (No such file \"/tmp/a.mp4\")";
  v.report.diagnostics = {{"file", "", v.report.message, true}};
  v.report.pads = {Pad("file", true, true), Pad("queue", false, false)};
  p = ProblemsOf(v);
  GPS_CHECK(p == (std::vector<Problem>{{"file", v.report.message, ""}}));

  std::puts("-- a pad that never came");
  v = {};
  v.report.status = Status::kPadMissing;
  v.report.message = "the plan needs pad d.src_1";
  v.report.missing = {{"d", "src_%u", 1}};
  const std::string queues = "A queue is missing: … at the beginning of each.";
  gps::doc::Validation forked;
  forked.report.status = v.report.status;
  forked.report.message = queues;
  forked.report.error_element = "t";
  forked.report.diagnostics = {{"t", "src_%u#0", queues, true, {"queue"}},
                               {"t", "src_%u#1", queues, true, {"queue"}}};
  const auto both = gps::doc::ProblemsOf(forked);  // one, with one button
  GPS_CHECK(both.size() == 1 && both[0].element == "t" && both[0].remedy &&
            WordOf(*both[0].remedy) == "Put a queue in each branch of t");
  v.report.diagnostics = {{"d", "src_%u#1", "d.src_%u#1", false}};
  p = ProblemsOf(v);
  GPS_CHECK(p.size() == 1 && p[0].element == "d" && p[0].is_error);

  std::puts("-- out of time, with nobody to blame");
  v = {};
  v.report.status = Status::kTimeout;
  v.report.message = "nothing came";
  p = ProblemsOf(v);
  GPS_CHECK(p == (std::vector<Problem>{{"", "Nothing came.", ""}}));

  std::puts("-- unfinished: open ends, and what no source leads to");
  v = {};
  v.report.pads = {Pad("cam", true, false), Pad("mix", false, false),
                   Pad("mix", true, true)};
  v.left = {"lonely"};
  p = ProblemsOf(v);
  GPS_CHECK_EQ(p.size(), 3U);
  GPS_CHECK_EQ(gps::doc::ErrorsIn(p), 0);
  GPS_CHECK(p[0].element == "cam" && Contains(p[0].text, "Click the +"));
  GPS_CHECK(p[1].element == "mix" && p[2].element == "lonely");

  std::puts("-- a part: what it is, which names its free pads");
  v = {};
  v.report.message = "This is a part: q.sink is free.";
  v.report.part = true;
  v.report.pads = {Pad("q", false, false)};
  p = ProblemsOf(v);
  GPS_CHECK(p.size() == 1 && !p[0].is_error && p[0].element.empty() &&
            p[0].text == v.report.message);

  std::puts("-- all is well");
  v = {};
  v.report.complete = true;
  v.report.pads = {Pad("cam", true, true)};
  GPS_CHECK(ProblemsOf(v).empty());

  std::puts("-- a run's end is a problem when nobody asked for it");
  using End = gps::engine::RunResult::End;
  GPS_CHECK(!gps::doc::ProblemOf({End::kEos, "", "", 5}));
  GPS_CHECK(!gps::doc::ProblemOf({End::kInterrupted, "", "", 5}));
  const auto cut =
      gps::doc::ProblemOf({End::kInterrupted, "cut off", "out", 5});
  GPS_CHECK(cut && !cut->is_error && cut->element == "out");
  const auto ended = gps::doc::ProblemOf({End::kError, "no camera", "cam", 5});
  GPS_CHECK(ended && ended->Line() == "cam: No camera.");
  return gps::testing::Finish("problems_test");
}
