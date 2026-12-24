// problems_test.cc – reports as the engine gives them: each thing is told
// once, errors before what is only unfinished.
// SPDX-License-Identifier: MIT
#include "doc/problems/problems.h"

#include <cstdio>
#include <string>
#include <vector>

#include "doc/session/session.h"
#include "engine/api/api.h"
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
Validation RefusedLink(const std::string& reason) {
  Validation v;
  v.report.status = Status::kTimeout;
  v.report.message =
      "timed out: no buffer arrived within 10000 ms; refused link: scale.src "
      "-> volume.sink: " +
      reason;
  v.report.refused = {{{"scale", "src", -1}, {"volume", "sink"}, reason}};
  v.report.diagnostics = {
      {"scale", "src", "scale.src -> volume.sink: " + reason, true}};
  v.report.pads = {Pad("scale", true, false), Pad("volume", false, false)};
  return v;
}

}  // namespace

int main() {
  std::puts("-- a refused link is one problem, in words");
  const std::string caps =
      "caps do not match: [video/x-raw, width=(int)640] and [audio/x-raw, "
      "format=(string){ F32LE, S16LE }]";
  std::vector<Problem> p = ProblemsOf(RefusedLink(caps));
  GPS_CHECK_EQ(p.size(), 1U);
  GPS_CHECK_EQ(p[0].element, "scale");
  GPS_CHECK_EQ(p[0].text,
               "Cannot be linked to volume. It gives raw video, volume takes "
               "raw audio.");
  GPS_CHECK_EQ(p[0].more, caps);
  GPS_CHECK_EQ(gps::doc::ErrorsIn(p), 1);
  p = ProblemsOf(RefusedLink("the sink pad is already linked"));
  GPS_CHECK_EQ(p.size(), 1U);
  GPS_CHECK_EQ(p[0].Line(),
               "scale: Cannot be linked to volume. The sink pad is already "
               "linked.");
  p = ProblemsOf(
      RefusedLink("caps do not match: [video/x-raw, format=(string)RGB] and "
                  "[video/x-raw, format=(string)I420]"));
  GPS_CHECK(p.size() == 1 && Contains(p[0].text, "Both carry raw video"));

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

  std::puts("-- nothing that could play");
  v = {};
  v.report.message = "there is nothing to play";
  p = ProblemsOf(v);
  GPS_CHECK(p.size() == 1 && !p[0].is_error &&
            p[0].text == "There is nothing to play.");

  std::puts("-- all is well");
  v = {};
  v.report.complete = true;
  v.report.pads = {Pad("cam", true, true)};
  GPS_CHECK(ProblemsOf(v).empty());

  std::puts("-- a run's end is a problem when nobody asked for it");
  using End = gps::engine::RunResult::End;
  GPS_CHECK(!gps::doc::ProblemOf({End::kEos, "", "", 5}));
  GPS_CHECK(!gps::doc::ProblemOf({End::kInterrupted, "", "", 5}));
  const auto ended = gps::doc::ProblemOf({End::kError, "no camera", "cam", 5});
  GPS_CHECK(ended && ended->Line() == "cam: No camera.");
  return gps::testing::Finish("problems_test");
}
