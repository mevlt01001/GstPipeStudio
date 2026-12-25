// validate_test.cc – the engine's validation contract, on the engine in this
// process. engine.supervisor must pass the same cases.
// SPDX-License-Identifier: MIT
#include <stdlib.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include <gst/base/gstbasesink.h>
#include <gst/gst.h>

#include "engine/api/api.h"
#include "engine/local/local.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "testing/check.h"

namespace engine = gps::engine;
namespace model = gps::model;
using gps::testing::Contains;
using model::Plan;
using Status = engine::Report::Status;
using Presence = model::PadPresence;

namespace {

std::string g_dir;  // the fixtures: av.avi, video_only.avi, random.bin

Plan::Element El(const std::string& name, const std::string& factory,
                 std::map<std::string, std::string> props = {},
                 std::map<std::string, int> request_src = {}) {
  return {name, factory, std::move(props), std::move(request_src)};
}

Plan::Link Ln(const std::string& src, const std::string& src_pad,
              const std::string& sink, const std::string& sink_pad,
              const std::string& caps = "",
              std::map<std::string, std::string> pad_props = {}) {
  return {*model::SrcFromText(src, src_pad),
          {sink, sink_pad},
          caps,
          std::move(pad_props)};
}

// latesink: as the sinks of a screen do, it says only once it is started which
// formats it takes: I420.
GstCaps* LateCaps(GstBaseSink* sink, GstCaps*) {
  return gst_caps_from_string(
      GST_STATE(sink) == GST_STATE_NULL ? "ANY" : "video/x-raw,format=I420");
}

void LateClass(gpointer its, gpointer) {
  GstElementClass* const element = GST_ELEMENT_CLASS(its);
  GstCaps* const any = gst_caps_new_any();
  gst_element_class_add_pad_template(
      element, gst_pad_template_new("sink", GST_PAD_SINK, GST_PAD_ALWAYS, any));
  gst_caps_unref(any);
  gst_element_class_set_static_metadata(element, "Late", "Sink/Video",
                                        "Takes I420", "a test");
  GST_BASE_SINK_CLASS(its)->get_caps = LateCaps;
}

void HaveLateSink() {
  const GType type = g_type_register_static_simple(
      GST_TYPE_BASE_SINK, "GpsLateSink", sizeof(GstBaseSinkClass), LateClass,
      sizeof(GstBaseSink), nullptr, GTypeFlags{});
  GPS_CHECK(gst_element_register(nullptr, "latesink", GST_RANK_NONE, type));
}

std::string g_log;

engine::Report Validate(const Plan& plan, std::int64_t timeout_ms = 10000) {
  engine::LocalEngine e;
  engine::CancelToken cancel;
  g_log.clear();
  return e.Validate(
      plan, {timeout_ms, [](const std::string& l) { g_log += l + "\n"; }},
      cancel);
}

const engine::PadReport* Pad(const engine::Report& r,
                             const std::string& element,
                             const std::string& identity, bool src = true) {
  for (const auto& p : r.pads) {
    if (p.element == element && p.identity == identity && p.is_src == src) {
      return &p;
    }
  }
  return nullptr;
}

bool Starts(const std::string& text, const std::string& head) {
  return text.rfind(head, 0) == 0;
}

std::string RefusedText(const engine::Report& r, size_t i) {
  const auto& f = r.refused.at(i);
  return model::DisplayName(f.src) + " -> " + model::DisplayName(f.sink) +
         ": " + f.reason;
}

void ChainAndDemux() {
  std::puts("-- chain: a free src pad gets a temporary end and its caps");
  Plan p;
  p.elements = {El("src", "videotestsrc", {{"num-buffers", "5"}}),
                El("conv", "videoconvert")};
  p.links = {Ln("src", "src", "conv", "sink")};
  auto r = Validate(p);
  GPS_CHECK(r.status == Status::kOk);
  const auto* end = Pad(r, "conv", "src");
  GPS_CHECK(end && end->temporary_end && !end->linked &&
            Starts(end->caps, "video/x-raw") &&
            end->presence == Presence::kAlways);
  GPS_CHECK(end && !end->allowed_structures.empty());
  GPS_CHECK(Pad(r, "conv", "sink", false) &&
            Pad(r, "conv", "sink", false)->linked);
  GPS_CHECK(!r.complete);
  p.elements.push_back(El("out", "fakesink"));
  p.links.push_back(Ln("conv", "src", "out", "sink"));
  r = Validate(p);
  GPS_CHECK(r.status == Status::kOk && r.complete);
  GPS_CHECK(Contains(g_log, "PLAYING"));

  std::puts("-- demux: Sometimes pads by template and ordinal");
  Plan d;
  d.elements = {El("file", "filesrc", {{"location", g_dir + "/av.avi"}}),
                El("dm", "avidemux")};
  d.links = {Ln("file", "src", "dm", "sink")};
  r = Validate(d);
  GPS_CHECK(r.status == Status::kOk);
  const auto* v = Pad(r, "dm", "video_%u#0");
  GPS_CHECK(v && v->temporary_end && v->presence == Presence::kSometimes &&
            v->template_name == "video_%u" && Starts(v->caps, "image/jpeg"));
  GPS_CHECK(Pad(r, "dm", "audio_%u#0") &&
            Starts(Pad(r, "dm", "audio_%u#0")->caps, "audio/x-raw"));
  GPS_CHECK(Contains(g_log, "temporary end") && !v->spare && !r.complete);

  std::puts("-- its video is linked: it plays without its sound");
  d.elements.push_back(El("out", "fakesink"));
  d.links.push_back(Ln("dm", "video_%u#0", "out", "sink"));
  r = Validate(d);
  GPS_CHECK(r.status == Status::kOk && r.complete);
  GPS_CHECK(Pad(r, "dm", "audio_%u#0") && Pad(r, "dm", "audio_%u#0")->spare);
}

void RequestPads() {
  std::puts(
      "-- tee requestSrc=2, then a compositor with two Request sinks, a caps "
      "choice and a pad property");
  Plan p;
  p.elements = {El("src", "videotestsrc", {{"num-buffers", "5"}}),
                El("t", "tee", {}, {{"src_%u", 2}})};
  p.links = {Ln("src", "src", "t", "sink")};
  auto r = Validate(p);
  GPS_CHECK(r.status == Status::kOk);
  GPS_CHECK(Pad(r, "t", "src_%u#0") &&
            Pad(r, "t", "src_%u#0")->presence == Presence::kRequest);
  GPS_CHECK(Pad(r, "t", "src_%u#1") && !Pad(r, "t", "src_%u#2"));

  Plan m;
  m.elements = {El("a", "videotestsrc", {{"num-buffers", "5"}}),
                El("b", "videotestsrc", {{"num-buffers", "5"}}),
                El("mix", "compositor"), El("out", "fakesink")};
  m.links = {
      Ln("a", "src", "mix", "sink_%u"),
      Ln("b", "src", "mix", "sink_%u",
         "video/x-raw, width=(int)160, height=(int)120", {{"xpos", "50"}}),
      Ln("mix", "src", "out", "sink")};
  r = Validate(m);
  GPS_CHECK(r.status == Status::kOk && r.complete && r.refused.empty());
  GPS_CHECK(Pad(r, "b", "src") &&
            Contains(Pad(r, "b", "src")->caps, "width=(int)160"));
  int linked_sinks = 0;
  for (const auto& pr : r.pads) {
    linked_sinks += pr.element == "mix" && !pr.is_src && pr.linked &&
                    pr.identity == "sink_%u";
  }
  GPS_CHECK_EQ(linked_sinks, 2);
  GPS_CHECK(Contains(g_log, "::xpos = 50"));

  std::puts(
      "-- a tee without src pads: GStreamer's not-linked, nothing special");
  Plan none;
  none.elements = {El("src", "videotestsrc", {{"num-buffers", "5"}}),
                   El("t", "tee")};
  none.links = {Ln("src", "src", "t", "sink")};
  r = Validate(none);
  GPS_CHECK(r.status == Status::kError && r.error_element == "src" &&
            Contains(r.message, "not-linked"));
  GPS_CHECK(!r.diagnostics.empty() && r.diagnostics.front().element == "src");
}

void SecondSinkAndUnknownData() {
  std::puts("-- a free second Always sink does not make a plan incomplete");
  Plan p;
  p.elements = {El("v", "videotestsrc", {{"num-buffers", "5"}}),
                El("ov", "cc708overlay"), El("out", "fakesink")};
  p.links = {Ln("v", "src", "ov", "video_sink"),
             Ln("ov", "src", "out", "sink")};
  auto r = Validate(p);
  GPS_CHECK(r.status == Status::kOk && r.complete);
  GPS_CHECK(Pad(r, "ov", "cc_sink", false) &&
            !Pad(r, "ov", "cc_sink", false)->linked);

  std::puts("-- unknown data, alone and next to a healthy branch");
  Plan u;
  u.elements = {El("f", "filesrc", {{"location", g_dir + "/random.bin"}})};
  r = Validate(u);
  GPS_CHECK(r.status == Status::kOk && !r.complete);
  GPS_CHECK(Pad(r, "f", "src") && Pad(r, "f", "src")->unknown_data &&
            Pad(r, "f", "src")->caps.empty());
  u.elements.push_back(El("v", "videotestsrc", {{"num-buffers", "5"}}));
  u.elements.push_back(El("k", "fakesink"));
  u.links = {Ln("v", "src", "k", "sink")};
  r = Validate(u, 5000);
  GPS_CHECK(r.status == Status::kOk && r.ms < 3000);
  GPS_CHECK(Pad(r, "v", "src") && Pad(r, "v", "src")->linked &&
            !Pad(r, "v", "src")->unknown_data);

  std::puts(
      "-- a known file is not unknown; its caps are read at the end's "
      "fakesink");
  Plan k;
  k.elements = {El("f", "filesrc", {{"location", g_dir + "/av.avi"}})};
  r = Validate(k);
  GPS_CHECK(Pad(r, "f", "src") && !Pad(r, "f", "src")->unknown_data &&
            Pad(r, "f", "src")->caps == "video/x-msvideo");
}

void Problems() {
  std::puts("-- wrong file, unknown factory");
  Plan w;
  w.elements = {
      El("src", "filesrc", {{"location", g_dir + "/does-not-exist.avi"}}),
      El("dm", "avidemux")};
  w.links = {Ln("src", "src", "dm", "sink")};
  auto r = Validate(w);
  GPS_CHECK(r.status == Status::kError && r.error_element == "src" &&
            Contains(r.message, "No such file"));
  Plan x;
  x.elements = {El("v", "videotestsrc"), El("x", "no_such_factory_xyz")};
  x.links = {Ln("v", "src", "x", "sink")};
  r = Validate(x);
  GPS_CHECK(r.status == Status::kError && r.error_element == "x" &&
            Contains(r.message, "no_such_factory_xyz") && r.pads.empty());

  std::puts(
      "-- pad-missing: answered at no-more-pads, and an Always name that does "
      "not exist");
  Plan m;
  m.elements = {
      El("file", "filesrc", {{"location", g_dir + "/video_only.avi"}}),
      El("dm", "avidemux"), El("q", "queue"), El("k", "fakesink")};
  m.links = {Ln("file", "src", "dm", "sink"),
             Ln("dm", "audio_%u#0", "q", "sink"), Ln("q", "src", "k", "sink")};
  r = Validate(m, 8000);
  GPS_CHECK(r.status == Status::kPadMissing && r.missing.size() == 1 &&
            r.ms < 3000);
  GPS_CHECK(!r.missing.empty() &&
            model::DisplayName(r.missing[0]) == "dm.audio_%u#0");
  GPS_CHECK(Contains(r.message, "dm.audio_0 never came"));
  Plan n;
  n.elements = {El("v", "videotestsrc", {{"num-buffers", "5"}}),
                El("k", "fakesink")};
  n.links = {Ln("v", "nope", "k", "sink")};
  r = Validate(n, 5000);
  GPS_CHECK(r.status == Status::kPadMissing && !r.missing.empty() &&
            model::DisplayName(r.missing[0]) == "v.nope");
}

// What a run would stop at before its first picture; the formats are told all
// the same.
void Places() {
  std::puts("-- a sink with no place to write to");
  const auto recorder = [](std::map<std::string, std::string> props) {
    Plan p;
    p.elements = {El("v", "videotestsrc", {{"num-buffers", "5"}}),
                  El("e", "jpegenc"),
                  El("filesink_1", "filesink", std::move(props))};
    p.links = {Ln("v", "src", "e", "sink"),
               Ln("e", "src", "filesink_1", "sink")};
    return p;
  };
  auto r = Validate(recorder({}));
  GPS_CHECK(r.status == Status::kError && r.error_element == "filesink_1" &&
            !r.complete);
  GPS_CHECK_EQ(r.message, "filesink_1 has no file: set its location");
  GPS_CHECK_EQ(r.diagnostics.size(), size_t{1});
  GPS_CHECK(Pad(r, "e", "src") && Contains(Pad(r, "e", "src")->caps, "jpeg"));
  r = Validate(recorder({{"location", g_dir + "/no/x.jpg"}}));
  GPS_CHECK_EQ(r.message, "filesink_1: there is no folder " + g_dir + "/no");
  r = Validate(recorder({{"location", g_dir + "/new.jpg"}}));
  GPS_CHECK(r.status == Status::kOk && r.complete);
  // Its values are checked as in a run.
  r = Validate(recorder({{"location", g_dir + "/x"}, {"buffer-mode", "odd"}}));
  GPS_CHECK(r.error_element == "filesink_1" &&
            Contains(r.message, "filesink_1.buffer-mode: 'odd'"));

  std::puts(
      "-- the muxer in a sink still refuses a format, and nobody has to "
      "listen");
  Plan p = recorder({{"location", g_dir + "/x%d.mp4"}});
  p.elements[1] = El("e", "pngenc");
  p.elements[2].factory = "splitmuxsink";
  p.links[1].sink.name = "video";
  r = Validate(p, 3000);
  GPS_CHECK(!r.complete && r.refused.size() == 1);
  Plan net;
  net.elements = {El("v", "videotestsrc", {{"num-buffers", "5"}}),
                  El("t", "tcpclientsink", {{"port", "1"}})};
  net.links = {Ln("v", "src", "t", "sink")};
  r = Validate(net);
  GPS_CHECK(r.status == Status::kOk && r.complete);
}

void RefusedLinks() {
  std::puts(
      "-- refused: the pad stays free and gets an end; what waits behind it is "
      "not waited for");
  Plan p;
  p.elements = {El("v", "videotestsrc", {{"num-buffers", "5"}}),
                El("k", "fakesink", {{"async", "false"}})};
  p.links = {Ln("v", "src", "k", "sink", "audio/x-raw")};
  auto r = Validate(p);
  GPS_CHECK(r.status == Status::kOk && !r.complete && r.refused.size() == 1);
  GPS_CHECK(!r.refused.empty() &&
            Starts(RefusedText(r, 0), "v.src -> k.sink: ") &&
            Contains(RefusedText(r, 0), "asks for raw audio"));
  GPS_CHECK(Pad(r, "v", "src") && Pad(r, "v", "src")->temporary_end &&
            Starts(Pad(r, "v", "src")->caps, "video/x-raw"));
  Plan s;
  s.elements = {El("v", "videotestsrc", {{"num-buffers", "5"}}),
                El("k", "fakesink")};
  s.links = {Ln("v", "src", "k", "sink", "audio/x-raw")};
  r = Validate(s);
  GPS_CHECK(
      r.status == Status::kError && r.refused.size() == 1 &&
      r.message ==
          "v gives raw video, but the link behind it asks for raw audio.");
  Plan t;
  t.elements = {El("v", "videotestsrc", {{"num-buffers", "5"}}),
                El("k", "fakesink", {{"async", "false"}})};
  t.links = {Ln("v", "src", "k", "sink", "video/x-raw, width=(int")};
  r = Validate(t);
  GPS_CHECK(r.refused.size() == 1 &&
            Contains(RefusedText(r, 0), "cannot be read"));
  std::puts("-- a refused Request sink is released again");
  Plan m;
  m.elements = {El("a", "audiotestsrc", {{"num-buffers", "5"}}),
                El("mix", "compositor")};
  m.links = {Ln("a", "src", "mix", "sink_%u")};
  r = Validate(m, 1500);
  GPS_CHECK(r.refused.size() == 1);
  int mix_sinks = 0;
  for (const auto& pr : r.pads) mix_sinks += pr.element == "mix" && !pr.is_src;
  GPS_CHECK_EQ(mix_sinks, 0);
}

// A fakesink that takes its time to start, as an element that loads a model
// does, and that fails then when its name says so.
constexpr gulong kSlowStartMs = 3500;

GstStateChangeReturn SlowChange(GstElement* element,
                                GstStateChange transition) {
  if (transition == GST_STATE_CHANGE_READY_TO_PAUSED) {
    g_usleep(kSlowStartMs * 1000);
    if (g_str_has_prefix(GST_OBJECT_NAME(element), "bad")) {
      GST_ELEMENT_ERROR(element, RESOURCE, FAILED, ("the model is broken"),
                        (nullptr));
      return GST_STATE_CHANGE_FAILURE;
    }
  }
  auto* parent = GST_ELEMENT_CLASS(
      g_type_class_peek(g_type_parent(g_type_from_name("GpsSlowSink"))));
  return parent->change_state(element, transition);
}

void SlowClass(gpointer klass, gpointer) {
  auto* element = GST_ELEMENT_CLASS(klass);
  element->change_state = SlowChange;
  gst_element_class_set_static_metadata(element, "Slow sink", "Sink",
                                        "Starts late", "GstPipeStudio");
}

void RegisterSlowSink() {
  GstElement* model = gst_element_factory_make("fakesink", nullptr);
  const GType parent = G_OBJECT_TYPE(model);
  gst_object_unref(model);
  GTypeQuery size;
  g_type_query(parent, &size);
  const GType type = g_type_register_static_simple(
      parent, "GpsSlowSink", static_cast<guint>(size.class_size), SlowClass,
      static_cast<guint>(size.instance_size), nullptr,
      static_cast<GTypeFlags>(0));
  gst_element_register(nullptr, "slowsink", GST_RANK_NONE, type);
}

// Loading says nothing about the input: every wait begins after it.
void SlowStart() {
  RegisterSlowSink();
  std::puts("-- live, a slow start: still waited for until the caps are there");
  Plan p;
  p.elements = {El("v", "videotestsrc", {{"is-live", "true"}}),
                El("k", "slowsink")};
  p.links = {Ln("v", "src", "k", "sink")};
  auto r = Validate(p, 0);
  GPS_CHECK(r.status == Status::kOk && r.complete);
  const engine::PadReport* src = Pad(r, "v", "src");
  GPS_CHECK(src && Contains(src->caps, "video/x-raw"));

  std::puts("-- what failed after a long start is said, not the timeout");
  p.elements[1].name = "bad";
  p.links = {Ln("v", "src", "bad", "sink")};
  r = Validate(p, 1000);
  GPS_CHECK(r.status == Status::kError && r.error_element == "bad");
  GPS_CHECK(Contains(r.message, "the model is broken"));
}

// A check that waited in vain says for whom.
void WhoWasSilent() {
  std::puts(
      "-- a source that sends nothing; an element that keeps all it gets");
  Plan p;  // the server waits for someone to connect
  p.elements = {El("s", "tcpserversrc", {{"port", "0"}}), El("q", "queue"),
                El("k", "fakesink")};
  p.links = {Ln("s", "src", "q", "sink"), Ln("q", "src", "k", "sink")};
  auto r = Validate(p, 1000);
  GPS_CHECK(r.status == Status::kTimeout && r.error_element == "s");
  GPS_CHECK_EQ(r.message,
               "Nothing came from s in 1 s. Does the other side send, and are "
               "the address and the port right?");
  p.elements = {El("v", "videotestsrc"), El("d", "valve", {{"drop", "true"}}),
                El("k", "fakesink")};
  p.links = {Ln("v", "src", "d", "sink"), Ln("d", "src", "k", "sink")};
  r = Validate(p, 1000);
  GPS_CHECK(r.status == Status::kTimeout && r.error_element == "d");
  GPS_CHECK_EQ(r.message,
               "d took pictures in but let none out in 1 s. Look at its "
               "properties.");
  std::puts("-- an input left free beside a source");
  p.elements = {El("q", "queue"), El("k", "fakesink"), El("v", "videotestsrc")};
  p.links = {Ln("q", "src", "k", "sink")};
  r = Validate(p, 500);
  GPS_CHECK(r.status == Status::kTimeout && r.error_element == "q" && !r.part);
  GPS_CHECK_EQ(r.message,
               "Nothing can come into q: its input has no link. Link a source "
               "to it.");
}

// No element is a source: nothing to wait for, and nothing wrong.
void Parts() {
  std::puts("-- a part: said at once, with its free pads");
  Plan p;
  p.elements = {El("q", "queue"), El("k", "fakesink")};
  p.links = {Ln("q", "src", "k", "sink")};
  auto r = Validate(p);
  GPS_CHECK(r.status == Status::kOk && r.part && !r.complete && r.ms < 5000);
  GPS_CHECK(
      Starts(r.message, "This is a part: q.sink is free for what comes in. "));
  // An output that comes with the stream has not come, and is not missed.
  p.elements = {El("d", "avidemux"), El("q", "queue")};
  p.links = {Ln("d", "video_%u#0", "q", "sink")};
  r = Validate(p);
  GPS_CHECK(r.status == Status::kOk && r.part && r.missing.empty());
  GPS_CHECK(Contains(r.message, "d.sink is free for what comes in, q.src "));

  std::puts("-- what is wrong in it is said instead");
  p.elements = {El("t", "tee", {}, {{"src_%u", 2}}), El("k1", "fakesink"),
                El("k2", "fakesink")};
  p.links = {Ln("t", "src_%u#0", "k1", "sink"),
             Ln("t", "src_%u#1", "k2", "sink")};
  r = Validate(p);
  GPS_CHECK(r.status == Status::kError && r.part && r.error_element == "t" &&
            Starts(r.message, "A queue is missing: ") && r.ms < 5000);
  p.elements = {El("a", "audioconvert"), El("c", "videoconvert")};
  p.links = {Ln("a", "src", "c", "sink")};
  r = Validate(p);
  GPS_CHECK(r.status == Status::kError && r.refused.size() == 1);
  p.elements = {El("k", "filesink")};
  p.links.clear();
  r = Validate(p);
  GPS_CHECK(r.status == Status::kError && r.error_element == "k");

  std::puts("-- nothing at all is not a part");
  r = Validate(Plan{});
  GPS_CHECK(r.status == Status::kOk && !r.part && !r.complete);
  GPS_CHECK_EQ(r.message,
               "There is nothing to play yet: add an element to begin.");
}

void TimingAndLive() {
  std::puts(
      "-- tee straight into two sinks times out; a queue per branch settles");
  Plan p;
  p.elements = {El("v", "videotestsrc", {{"num-buffers", "30"}}),
                El("t", "tee", {}, {{"src_%u", 2}}), El("k1", "fakesink"),
                El("k2", "fakesink")};
  p.links = {Ln("v", "src", "t", "sink"), Ln("t", "src_%u#0", "k1", "sink"),
             Ln("t", "src_%u#1", "k2", "sink")};
  auto r = Validate(p, 1500);
  GPS_CHECK(r.status == Status::kTimeout && r.ms >= 1500 && r.ms < 4500 &&
            !r.pads.empty());
  GPS_CHECK_EQ(r.message,
               "A queue is missing: the branches after t wait for each other. "
               "Put a queue at the beginning of each.");
  GPS_CHECK(r.error_element == "t" && r.diagnostics.size() == 2 &&
            r.diagnostics[0].element == "t");
  GPS_CHECK(r.diagnostics[0].pad == "src_%u#0" &&
            r.diagnostics[1].pad == "src_%u#1" &&
            r.diagnostics[1].between == std::vector<std::string>{"queue"});
  p.elements.insert(p.elements.end(), {El("q1", "queue"), El("q2", "queue")});
  p.links = {Ln("v", "src", "t", "sink"), Ln("t", "src_%u#0", "q1", "sink"),
             Ln("t", "src_%u#1", "q2", "sink"), Ln("q1", "src", "k1", "sink"),
             Ln("q2", "src", "k2", "sink")};
  r = Validate(p, 5000);
  GPS_CHECK(r.status == Status::kOk && r.complete);

  std::puts("-- a live source waiting for input settles as ok, and is told");
  Plan u;
  u.elements = {El("u", "udpsrc", {{"port", "0"}}), El("k", "fakesink")};
  u.links = {Ln("u", "src", "k", "sink")};
  r = Validate(u, 6000);
  GPS_CHECK(r.status == Status::kOk && r.complete && r.ms < 5500);
  GPS_CHECK(Starts(r.message, "Nothing came from u in 3") &&
            Contains(r.message, "Does the other side send"));
  u.elements[0] = El("u", "filesrc", {{"location", "/dev/null"}});
  r = Validate(u, 6000);
  GPS_CHECK(r.status == Status::kOk);
  GPS_CHECK_EQ(r.message, "Nothing came from u before its end.");

  std::puts("-- cancel ends it at once, and says so");
  engine::LocalEngine e;
  engine::CancelToken cancel;
  cancel.Cancel();
  p.links.pop_back();
  r = e.Validate(p, {600000, {}}, cancel);
  GPS_CHECK(r.status == Status::kError &&
            r.message ==
                "stopped before the pipeline settled, "
                "because the tool was asked to stop");

  std::puts("-- two validations in one process leak nothing into each other");
  Plan d;
  d.elements = {El("file", "filesrc", {{"location", g_dir + "/av.avi"}}),
                El("dm", "avidemux")};
  d.links = {Ln("file", "src", "dm", "sink")};
  const auto first = Validate(d);
  Plan o;
  o.elements = {El("v", "videotestsrc", {{"num-buffers", "3"}}),
                El("conv", "videoconvert")};
  o.links = {Ln("v", "src", "conv", "sink")};
  const auto between = Validate(o);
  const auto second = Validate(d);
  GPS_CHECK(first.pads.size() == second.pads.size() &&
            !Pad(second, "conv", "src") && !Pad(between, "dm", "audio_%u#0"));
}

// GStreamer says "not-negotiated" in the name of the element whose thread it
// was. A check says where, and what helps.
void FormatsThatDoNotMeet() {
  std::puts("-- formats that do not meet: which link, and what to put there");
  // Pictures whose format is only known when they come: PNG, opened again.
  const auto opened = [](std::vector<Plan::Element> then,
                         std::vector<Plan::Link> links) {
    Plan p;
    p.elements = {El("s", "videotestsrc", {{"num-buffers", "5"}}),
                  El("e", "pngenc"), El("d", "pngdec")};
    p.links = {Ln("s", "src", "e", "sink", "video/x-raw,format=RGB"),
               Ln("e", "src", "d", "sink")};
    p.elements.insert(p.elements.end(), then.begin(), then.end());
    p.links.insert(p.links.end(), links.begin(), links.end());
    return Validate(p);
  };
  const auto says = [](const engine::Report& r, const std::string& element,
                       const std::string& pad, const std::string& message,
                       const std::vector<std::string>& between) {
    if (r.message != message) std::printf("   says: %s\n", r.message.c_str());
    GPS_CHECK(r.status == Status::kError && r.message == message);
    GPS_CHECK(!r.diagnostics.empty() && r.diagnostics[0].element == element &&
              r.diagnostics[0].pad == pad &&
              r.diagnostics[0].between == between);
    GPS_CHECK(r.ms < 5000);
  };

  // The link behind an element that cannot change the format asks for another.
  says(opened({El("scale", "videoscale"), El("k", "fakesink")},
              {Ln("d", "src", "scale", "sink"),
               Ln("scale", "src", "k", "sink", "video/x-raw,format=GRAY8")}),
       "scale", "src",
       "scale gives RGB, but the link behind it asks for GRAY8. Put "
       "videoconvert behind scale.",
       {"videoconvert"});
  // Across a queue, whose own thread meets the error; another branch is fine.
  const std::vector<Plan::Element> branches{
      El("t", "tee", {}, {{"src_%u", 2}}), El("q", "queue"), El("q2", "queue"),
      El("k2", "fakesink"), El("k", "fakesink")};
  auto elements = branches;
  elements.push_back(El("tint", "alphacolor"));
  says(opened(elements,
              {Ln("d", "src", "t", "sink"), Ln("t", "src_%u#0", "q2", "sink"),
               Ln("q2", "src", "k2", "sink"), Ln("t", "src_%u#1", "q", "sink"),
               Ln("q", "src", "tint", "sink"), Ln("tint", "src", "k", "sink")}),
       "q", "src",
       "q gives RGB, but tint takes only RGBA, BGRA or 3 others. Put "
       "videoconvert between them.",
       {"videoconvert"});
  // Known before anything plays: nothing is waited for, and the one that asks
  // is named, not the queue before it.
  elements = branches;
  elements.push_back(El("theora", "theoraenc"));
  says(opened(elements,
              {Ln("d", "src", "t", "sink"), Ln("t", "src_%u#0", "q2", "sink"),
               Ln("q2", "src", "k2", "sink"), Ln("t", "src_%u#1", "q", "sink"),
               Ln("q", "src", "theora", "sink"),
               Ln("theora", "src", "k", "sink")}),
       "t", "src_%u#1",
       "t gives RGBA, RGB or 3 others, but theora takes only I420, Y42B or "
       "Y444. Put videoconvert between them.",
       {"videoconvert"});
  // Caps on the link that the element behind cannot take, and caps that the
  // one in front cannot make.
  const auto tinted = [](const std::string& before, const std::string& after) {
    Plan p;
    p.elements = {El("s", "videotestsrc", {{"num-buffers", "5"}}),
                  El("tint", "alphacolor"), El("k", "fakesink")};
    p.links = {Ln("s", "src", "tint", "sink", before),
               Ln("tint", "src", "k", "sink", after)};
    return Validate(p);
  };
  const std::vector<std::string> convert{"videoconvert"};
  auto r = tinted("video/x-raw,format=I420", "");
  says(r, "s", "src",
       "s gives I420, as the link behind it asks, but tint takes only RGBA, "
       "BGRA or 3 others. Put videoconvert in front of tint.",
       convert);
  GPS_CHECK(!r.diagnostics[0].before_caps);
  r = tinted("", "video/x-raw,format=I420");
  // Which of its formats it names first is another in GStreamer 1.24.
  const std::string gives = r.message.substr(0, r.message.find(" or 3 others"));
  GPS_CHECK(gives.starts_with("tint gives "));
  says(r, "tint", "src",
       gives +
           " or 3 others, but the link behind it asks for I420. Put "
           "videoconvert behind tint.",
       convert);
  GPS_CHECK(r.diagnostics[0].before_caps);
  // With the right element there, all is well.
  const auto good = opened(
      {El("c", "videoconvert"), El("tint", "alphacolor"), El("k", "fakesink")},
      {Ln("d", "src", "c", "sink"), Ln("c", "src", "tint", "sink"),
       Ln("tint", "src", "k", "sink")});
  GPS_CHECK(good.status == Status::kOk && good.diagnostics.empty());

  // The file's video comes late, and a decoder stands before the link that is
  // wrong: the first link is refused, the one further on is told.
  const auto late = [](const std::vector<Plan::Element>& then,
                       const std::vector<Plan::Link>& links) {
    Plan p;
    p.elements = {El("file", "filesrc", {{"location", g_dir + "/av.avi"}}),
                  El("dm", "avidemux"),
                  El("q", "queue"),
                  El("d", "jpegdec"),
                  El("c", "videoconvert"),
                  El("tint", "alphacolor")};
    p.links = {Ln("file", "src", "dm", "sink"),
               Ln("dm", "video_%u#0", "q", "sink"), Ln("q", "src", "d", "sink"),
               Ln("d", "src", "c", "sink"), Ln("c", "src", "tint", "sink")};
    p.elements.insert(p.elements.end(), then.begin(), then.end());
    p.links.insert(p.links.end(), links.begin(), links.end());
    return Validate(p);
  };
  HaveLateSink();
  r = late({El("k", "latesink")}, {Ln("tint", "src", "k", "sink")});
  GPS_CHECK(r.message.starts_with("tint gives "));
  GPS_CHECK(Contains(r.message,
                     "but k takes only I420. Put videoconvert between them."));
  says(r, "tint", "src", r.message, convert);
  GPS_CHECK(r.refused.empty() && r.diagnostics.size() == 1);
  r = late({El("c2", "videoconvert"), El("k", "latesink")},
           {Ln("tint", "src", "c2", "sink"), Ln("c2", "src", "k", "sink")});
  GPS_CHECK(r.status == Status::kOk && r.diagnostics.empty());

  // Sound of another rate.
  Plan p;
  p.elements = {El("s", "audiotestsrc", {{"num-buffers", "5"}}),
                El("w", "wavenc"), El("r", "wavparse"), El("q", "queue"),
                El("k", "fakesink")};
  p.links = {Ln("s", "src", "w", "sink", "audio/x-raw,rate=44100,channels=2"),
             Ln("w", "src", "r", "sink"), Ln("r", "src", "q", "sink"),
             Ln("q", "src", "k", "sink", "audio/x-raw,rate=48000")};
  says(Validate(p), "q", "src",
       "q gives 44.1 kHz, but the link behind it asks for 48 kHz. Put "
       "audioresample behind q.",
       {"audioresample"});
}

}  // namespace

int main(int argc, char** argv) {
  gst_init(&argc, &argv);
  const char* script = std::getenv("GPS_FIXTURES");
  char dir[] = "/tmp/gps-validate-XXXXXX";
  if (!script || !mkdtemp(dir)) return 2;
  g_dir = dir;
  if (std::system(
          (std::string(script) + " " + g_dir + " >/dev/null 2>&1").c_str()) !=
      0) {
    return 2;
  }
  ChainAndDemux();
  RequestPads();
  SecondSinkAndUnknownData();
  Problems();
  Places();
  RefusedLinks();
  FormatsThatDoNotMeet();
  TimingAndLive();
  WhoWasSilent();
  Parts();
  SlowStart();
  std::system(("rm -rf " + g_dir).c_str());
  return gps::testing::Finish("validate_test");
}
