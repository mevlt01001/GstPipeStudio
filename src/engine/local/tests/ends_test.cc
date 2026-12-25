// ends_test.cc – how a run comes to its end when a source or a screen does not
// do as GStreamer's own do.
// SPDX-License-Identifier: MIT
#include <unistd.h>

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>

#include <gst/base/gstbasesink.h>
#include <gst/gst.h>

#include "engine/api/api.h"
#include "engine/local/local.h"
#include "engine/policy/policy.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "os/files/files.h"
#include "testing/check.h"

namespace engine = gps::engine;
namespace model = gps::model;
namespace os = gps::os;
using End = engine::RunResult::End;
using model::Plan;

namespace {

// plainsrc: buffers without end, and nothing that says it is a source. It does
// not know what to do with an end it is sent.
void Give(gpointer data) {
  auto* pad = static_cast<GstPad*>(data);
  if (GstEvent* begun =
          gst_pad_get_sticky_event(pad, GST_EVENT_STREAM_START, 0)) {
    gst_event_unref(begun);
  } else {
    gst_pad_push_event(pad, gst_event_new_stream_start("plain"));
    GstSegment segment;
    gst_segment_init(&segment, GST_FORMAT_TIME);
    gst_pad_push_event(pad, gst_event_new_segment(&segment));
  }
  if (gst_pad_push(pad, gst_buffer_new_allocate(nullptr, 16, nullptr)) !=
      GST_FLOW_OK) {
    gst_pad_pause_task(pad);
  }
}

gboolean Activate(GstPad* pad, GstObject*, GstPadMode, gboolean active) {
  return active ? gst_pad_start_task(pad, Give, pad, nullptr)
                : gst_pad_stop_task(pad);
}

void AddTemplate(gpointer klass, const char* name, GstPadDirection direction) {
  GstCaps* const any = gst_caps_new_any();
  gst_element_class_add_pad_template(
      GST_ELEMENT_CLASS(klass),
      gst_pad_template_new(name, direction, GST_PAD_ALWAYS, any));
  gst_caps_unref(any);
}

void SourceClass(gpointer klass, gpointer) {
  AddTemplate(klass, "src", GST_PAD_SRC);
  gst_element_class_set_static_metadata(GST_ELEMENT_CLASS(klass), "Plain",
                                        "Source", "Gives", "a test");
}

void SourceMade(GTypeInstance* its, gpointer) {
  GstPad* const pad = gst_pad_new_from_template(
      gst_element_class_get_pad_template(GST_ELEMENT_GET_CLASS(its), "src"),
      "src");
  gst_pad_set_activatemode_function(pad, Activate);
  gst_element_add_pad(GST_ELEMENT(its), pad);
}

// closedscreen: the user closes its window at the fifth picture.
GstFlowReturn Show(GstBaseSink* sink, GstBuffer*) {
  static std::map<GstBaseSink*, int> shown;
  if (++shown[sink] < 5) return GST_FLOW_OK;
  GST_ELEMENT_ERROR(sink, RESOURCE, NOT_FOUND, ("Output window was closed"),
                    (nullptr));
  return GST_FLOW_ERROR;
}

void ScreenClass(gpointer klass, gpointer) {
  AddTemplate(klass, "sink", GST_PAD_SINK);
  gst_element_class_set_static_metadata(GST_ELEMENT_CLASS(klass), "Closed",
                                        "Sink/Video", "Is closed", "a test");
  GST_BASE_SINK_CLASS(klass)->render = Show;
}

Plan::Element El(const std::string& name, const std::string& factory,
                 std::map<std::string, std::string> props = {}) {
  return {name, factory, std::move(props), {}};
}

Plan::Link Ln(const std::string& src, const std::string& src_pad,
              const std::string& sink, const std::string& sink_pad) {
  return {*model::SrcFromText(src, src_pad), {sink, sink_pad}, "", {}};
}

engine::RunResult Play(const Plan& plan, std::int64_t timeout_ms) {
  struct Quiet : engine::RunObserver {
    void Log(const std::string&) override {}
    void Sample(const engine::MetricsSample&) override {}
    void Finished(const engine::RunResult&) override {}
  };
  engine::LocalEngine e;
  engine::RunOptions options;
  options.timeout_ms = timeout_ms;
  return e.Run(plan, {}, options, std::make_shared<Quiet>()).Wait();
}

void ASourceThatDoesNotSaySo(const std::string& tmp) {
  engine::RunResult r = Play({{El("s", "plainsrc"), El("k", "fakesink")},
                              {Ln("s", "src", "k", "sink")},
                              {}},
                             300);
  GPS_CHECK(r.end == End::kTimeout);
  GPS_CHECK_EQ(r.message, std::string());
  GPS_CHECK(r.ms < 2000);

  r = Play({{El("s", "plainsrc"),
             El("k", "filesink", {{"location", tmp + "/plain.bin"}})},
            {Ln("s", "src", "k", "sink")},
            {}},
           300);
  GPS_CHECK_EQ(r.message, std::string());  // not "cut off before its end"
  GPS_CHECK(r.ms < 2000);
}

void AClosedScreen(const std::string& tmp) {
  engine::RunResult r =
      Play({{El("s", "videotestsrc"), El("k", "closedscreen")},
            {Ln("s", "src", "k", "sink")},
            {}},
           20'000);
  GPS_CHECK(r.end == End::kInterrupted);
  GPS_CHECK_EQ(r.message, std::string());
  GPS_CHECK_EQ(r.element, std::string());
  GPS_CHECK(r.ms < engine::policy::kEosWaitMs);

  // What is recorded beside it is finished.
  r = Play({{El("s", "videotestsrc", {{"is-live", "true"}}),
             {"t", "tee", {}, {{"src_%u", 2}}},
             El("q", "queue"),
             El("k", "closedscreen"),
             El("q2", "queue"),
             El("m", "avimux"),
             El("f", "filesink", {{"location", tmp + "/kept.avi"}})},
            {Ln("s", "src", "t", "sink"), Ln("t", "src_%u#0", "q", "sink"),
             Ln("q", "src", "k", "sink"), Ln("t", "src_%u#1", "q2", "sink"),
             Ln("q2", "src", "m", "video_%u"), Ln("m", "src", "f", "sink")},
            {}},
           20'000);
  GPS_CHECK(r.end == End::kInterrupted);
  GPS_CHECK_EQ(r.message, std::string());
  GPS_CHECK(r.ms < engine::policy::kEosWaitMs + 1000);
  const auto kept = os::ReadFile(tmp + "/kept.avi");
  GPS_CHECK(kept && kept->find("idx1") != std::string::npos);  // its index
}

}  // namespace

int main(int argc, char** argv) {
  const std::string tmp =
      std::string(g_get_tmp_dir()) + "/gps-ends-" + std::to_string(getpid());
  GPS_CHECK(!os::MakeFolder(tmp));
  gst_init(&argc, &argv);
  GPS_CHECK(gst_element_register(
      nullptr, "plainsrc", GST_RANK_NONE,
      g_type_register_static_simple(
          GST_TYPE_ELEMENT, "GpsPlainSource", sizeof(GstElementClass),
          SourceClass, sizeof(GstElement), SourceMade, GTypeFlags{})));
  GPS_CHECK(gst_element_register(
      nullptr, "closedscreen", GST_RANK_NONE,
      g_type_register_static_simple(
          GST_TYPE_BASE_SINK, "GpsClosedScreen", sizeof(GstBaseSinkClass),
          ScreenClass, sizeof(GstBaseSink), nullptr, GTypeFlags{})));
  ASourceThatDoesNotSaySo(tmp);
  AClosedScreen(tmp);
  os::Remove(tmp);
  return gps::testing::Finish("ends_test");
}
