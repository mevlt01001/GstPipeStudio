// answer_test.cc – what a person reads of a check, a run and a measurement.
// SPDX-License-Identifier: MIT
#include "doc/answer/answer.h"

#include <cstddef>
#include <cstdio>
#include <string>

#include "doc/trend/trend.h"
#include "engine/api/api.h"
#include "model/plan/plan.h"
#include "testing/check.h"

namespace {

namespace doc = gps::doc;
namespace engine = gps::engine;
using gps::model::Plan;
using Status = engine::Report::Status;

engine::PadReport Out(const std::string& element, const std::string& pad,
                      const std::string& identity, const std::string& caps) {
  engine::PadReport p;
  p.element = element;
  p.pad = pad;
  p.identity = identity;
  p.is_src = p.linked = true;
  p.caps = caps;
  return p;
}

}  // namespace

int main() {
  Plan plan;
  plan.elements.resize(1);
  plan.links = {{{"camera", "src", -1}, {"t", "sink"}, "", {}},
                {{"t", "src_%u", 0}, {"screen", "sink"}, "", {}}};
  const std::string caps =
      "video/x-raw, format=(string)I420, width=(int)640, height=(int)480";
  engine::Report r;
  r.pads = {Out("camera", "src", "src", caps),
            Out("t", "src_0", "src_%u#0", "")};

  std::puts("-- a check: the verdict, then each link with its format");
  r.complete = true;
  const std::string links =
      "\n\n  camera → t         640×480, I420"
      "\n  t.src_0 → screen   nothing came yet";
  GPS_CHECK_EQ(doc::Said(r, plan),
               "✓ Every link agrees on a format. Ready to run." + links);

  r.message = "Nothing came from camera in 3 s.";
  GPS_CHECK_EQ(doc::Said(r, plan), "✓ Ready to run. " + r.message + links);
  r.message.clear();

  std::puts("-- not complete: what is free is said");
  r.complete = false;
  r.pads.push_back(Out("t", "src_1", "src_%u#1", caps));
  r.pads.back().linked = false;
  r.pads.back().temporary_end = true;
  GPS_CHECK_EQ(doc::Said(r, plan),
               "✓ What is there fits together. To run it, link what is still "
               "free." +
                   links + "\n  t.src_1 → (free)   640×480, I420");
  r.message = "This is a part: t.src_1 is free.";
  r.pads = {Out("camera", "src", "src", "")};
  GPS_CHECK_EQ(doc::Said(r, plan), "✓ " + r.message);
  r.pads.clear();
  GPS_CHECK_EQ(doc::Said(r, Plan{}), r.message);  // nothing there, nothing good

  std::puts("-- one problem is the verdict; its element is named once");
  r.status = Status::kError;
  r.message = "Could not open the file.";
  r.error_element = "file";
  r.diagnostics = {{"file", "", r.message, true}};
  GPS_CHECK_EQ(doc::Said(r, plan), "✗ file: Could not open the file.");
  r.message = "file has no file: set its location";
  r.diagnostics = {{"file", "", r.message, true}};
  GPS_CHECK_EQ(doc::Said(r, plan), "✗ file has no file: set its location");
  r.error_element.clear();
  r.message = "a.conf: line 3: no such key";  // before there were elements
  r.diagnostics.clear();
  GPS_CHECK_EQ(doc::Said(r, {}), "✗ a.conf: line 3: no such key");

  r.error_element = "queue_1";
  r.message = "Nothing can come into queue_1: its input has no link.";
  GPS_CHECK_EQ(doc::Said(r, plan), "✗ " + r.message);
  r.message = "Nothing can come into queue_12.";
  GPS_CHECK_EQ(doc::Said(r, plan), "✗ queue_1: " + r.message);

  std::puts("-- several");
  r.error_element.clear();
  r.message = "a gives RGB, but b takes only I420.";
  r.diagnostics = {{"a", "src", "a.src -> b.sink: " + r.message, true},
                   {"k", "", "no place to write to", true}};
  GPS_CHECK_EQ(doc::Said(r, plan),
               "✗ 2 problems:\n  a.src -> b.sink: " + r.message +
                   "\n  k: no place to write to");
  r.status = Status::kPadMissing;
  r.message = "d.audio_0 never came";
  r.missing = {{"d", "audio_0", -1}, {"d", "audio_1", -1}};
  r.diagnostics = {{"d", "audio_0", "d.audio_0", false},
                   {"d", "audio_1", "d.audio_1", false}};
  GPS_CHECK_EQ(doc::Said(r, plan),
               "✗ 2 problems:\n  " + r.message + "\n  the same with d.audio_1");

  std::puts("-- how a run ended");
  using End = engine::RunResult::End;
  const auto run = [](End end, const std::string& message = "",
                      const std::string& element = "") {
    return doc::Said(engine::RunResult{end, message, element, 3210});
  };
  GPS_CHECK_EQ(run(End::kEos), "✓ Played to its end in 3.2 s.");
  GPS_CHECK_EQ(run(End::kInterrupted), "✓ Stopped after 3.2 s.");
  GPS_CHECK_EQ(doc::Said({End::kInterrupted, "cut off", "out", 3200}),
               "✗ Stopped after 3.2 s. out: cut off");
  GPS_CHECK_EQ(run(End::kTimeout),
               "✓ Stopped after 3.2 s, when its time was up.");
  GPS_CHECK_EQ(
      run(End::kInterrupted, "Nothing came from cam_0 in 5 s.", "cam_0"),
      "✗ Stopped after 3.2 s. Nothing came from cam_0 in 5 s.");
  GPS_CHECK_EQ(run(End::kError, "No such file.", "f"), "✗ f: No such file.");
  GPS_CHECK_EQ(run(End::kRefused, "t.src_1 has no link", "t"),
               "✗ t.src_1 has no link");

  std::puts("-- a measurement: names left, numbers right, only what is known");
  doc::Trend trend;
  for (int i = 1; i <= 4; ++i) {
    engine::ElementMetrics camera, q;
    camera.element = "camera";
    camera.output_buffers = i % 2 ? 7 : 8;  // 28 and 32 a second
    camera.age_ms = 0.5;
    q.element = "q";
    q.input_buffers = 7;
    q.output_buffers = 2;
    q.waiting_ms = 120;
    q.lost_buffers = 5;
    trend.Add(engine::MetricsSample{250.0 * i, {camera, q}});
  }
  const std::string table = doc::Said(trend);
  using gps::doc::Metric;  // the columns' names are doc.trend's
  std::size_t at = 0;
  for (const Metric m : {Metric::kInputRate, Metric::kOutputRate,
                         Metric::kWaiting, Metric::kLost, Metric::kAge}) {
    at = table.find(gps::doc::TitleOf(m), at);
    GPS_CHECK(at != std::string::npos);
  }
  GPS_CHECK(!gps::testing::Contains(
      table, std::string(gps::doc::TitleOf(Metric::kProcessing))));
  GPS_CHECK(gps::testing::Contains(table, "\ncamera   0   30 "));
  GPS_CHECK(gps::testing::Contains(table, "\nq       28    8 "));
  return gps::testing::Finish("answer_test");
}
