// validate_test.cc – the engine's validation contract: v2
// gstreamer/tests/update_test.cpp's scenarios, on the engine in this process.
// engine.supervisor (step 2d) must pass the same cases.
// SPDX-License-Identifier: MIT
#include <stdlib.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <utility>

#include <gst/gst.h>

#include "engine/api/api.h"
#include "engine/local/local.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "testing/check.h"

namespace engine = gps::engine;
namespace model = gps::model;
using gps::testing::contains;
using model::Plan;
using Status = engine::Report::Status;
using Presence = model::PadPresence;

namespace {

std::string g_dir;  // v2's fixtures: av.avi, video_only.avi, random.bin

Plan::Element el(const std::string& name, const std::string& factory,
                 std::map<std::string, std::string> props = {},
                 std::map<std::string, int> request_src = {}) {
  return {name, factory, std::move(props), std::move(request_src)};
}

Plan::Link ln(const std::string& src, const std::string& src_pad,
              const std::string& sink, const std::string& sink_pad,
              const std::string& caps = "",
              std::map<std::string, std::string> pad_props = {}) {
  return {*model::SrcFromText(src, src_pad),
          {sink, sink_pad},
          caps,
          std::move(pad_props)};
}

std::string g_log;

engine::Report validate(const Plan& plan, std::int64_t timeout_ms = 10000) {
  engine::LocalEngine e;
  engine::CancelToken cancel;
  g_log.clear();
  return e.validate(
      plan, {timeout_ms, [](const std::string& l) { g_log += l + "\n"; }},
      cancel);
}

const engine::PadReport* pad(const engine::Report& r,
                             const std::string& element,
                             const std::string& identity, bool src = true) {
  for (const auto& p : r.pads) {
    if (p.element == element && p.identity == identity && p.is_src == src) {
      return &p;
    }
  }
  return nullptr;
}

bool starts(const std::string& text, const std::string& head) {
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
  p.elements = {el("src", "videotestsrc", {{"num-buffers", "5"}}),
                el("conv", "videoconvert")};
  p.links = {ln("src", "src", "conv", "sink")};
  auto r = validate(p);
  GPS_CHECK(r.status == Status::kOk);
  const auto* end = pad(r, "conv", "src");
  GPS_CHECK(end && end->temporary_end && !end->linked &&
            starts(end->caps, "video/x-raw") &&
            end->presence == Presence::kAlways);
  GPS_CHECK(end && !end->allowed_structures.empty());
  GPS_CHECK(pad(r, "conv", "sink", false) &&
            pad(r, "conv", "sink", false)->linked);
  GPS_CHECK(!r.complete);
  p.elements.push_back(el("out", "fakesink"));
  p.links.push_back(ln("conv", "src", "out", "sink"));
  r = validate(p);
  GPS_CHECK(r.status == Status::kOk && r.complete);
  GPS_CHECK(contains(g_log, "PLAYING"));

  std::puts("-- demux: Sometimes pads by template and ordinal");
  Plan d;
  d.elements = {el("file", "filesrc", {{"location", g_dir + "/av.avi"}}),
                el("dm", "avidemux")};
  d.links = {ln("file", "src", "dm", "sink")};
  r = validate(d);
  GPS_CHECK(r.status == Status::kOk);
  const auto* v = pad(r, "dm", "video_%u#0");
  GPS_CHECK(v && v->temporary_end && v->presence == Presence::kSometimes &&
            v->template_name == "video_%u" && starts(v->caps, "image/jpeg"));
  GPS_CHECK(pad(r, "dm", "audio_%u#0") &&
            starts(pad(r, "dm", "audio_%u#0")->caps, "audio/x-raw"));
  GPS_CHECK(contains(g_log, "temporary end"));
}

void RequestPads() {
  std::puts(
      "-- tee requestSrc=2, then a compositor with two Request sinks, a caps "
      "choice and a pad property");
  Plan p;
  p.elements = {el("src", "videotestsrc", {{"num-buffers", "5"}}),
                el("t", "tee", {}, {{"src_%u", 2}})};
  p.links = {ln("src", "src", "t", "sink")};
  auto r = validate(p);
  GPS_CHECK(r.status == Status::kOk);
  GPS_CHECK(pad(r, "t", "src_%u#0") &&
            pad(r, "t", "src_%u#0")->presence == Presence::kRequest);
  GPS_CHECK(pad(r, "t", "src_%u#1") && !pad(r, "t", "src_%u#2"));

  Plan m;
  m.elements = {el("a", "videotestsrc", {{"num-buffers", "5"}}),
                el("b", "videotestsrc", {{"num-buffers", "5"}}),
                el("mix", "compositor"), el("out", "fakesink")};
  m.links = {
      ln("a", "src", "mix", "sink_%u"),
      ln("b", "src", "mix", "sink_%u",
         "video/x-raw, width=(int)160, height=(int)120", {{"xpos", "50"}}),
      ln("mix", "src", "out", "sink")};
  r = validate(m);
  GPS_CHECK(r.status == Status::kOk && r.complete && r.refused.empty());
  GPS_CHECK(pad(r, "b", "src") &&
            contains(pad(r, "b", "src")->caps, "width=(int)160"));
  int linked_sinks = 0;
  for (const auto& pr : r.pads) {
    linked_sinks += pr.element == "mix" && !pr.is_src && pr.linked &&
                    pr.identity == "sink_%u";
  }
  GPS_CHECK_EQ(linked_sinks, 2);
  GPS_CHECK(contains(g_log, "::xpos = 50"));

  std::puts(
      "-- a tee without src pads: GStreamer's not-linked, nothing special");
  Plan none;
  none.elements = {el("src", "videotestsrc", {{"num-buffers", "5"}}),
                   el("t", "tee")};
  none.links = {ln("src", "src", "t", "sink")};
  r = validate(none);
  GPS_CHECK(r.status == Status::kError && r.error_element == "src" &&
            contains(r.message, "not-linked"));
  GPS_CHECK(!r.diagnostics.empty() && r.diagnostics.front().element == "src");
}

void SecondSinkAndUnknownData() {
  std::puts("-- a free second Always sink does not make a plan incomplete");
  Plan p;
  p.elements = {el("v", "videotestsrc", {{"num-buffers", "5"}}),
                el("ov", "cc708overlay"), el("out", "fakesink")};
  p.links = {ln("v", "src", "ov", "video_sink"),
             ln("ov", "src", "out", "sink")};
  auto r = validate(p);
  GPS_CHECK(r.status == Status::kOk && r.complete);
  GPS_CHECK(pad(r, "ov", "cc_sink", false) &&
            !pad(r, "ov", "cc_sink", false)->linked);

  std::puts("-- unknown data, alone and next to a healthy branch");
  Plan u;
  u.elements = {el("f", "filesrc", {{"location", g_dir + "/random.bin"}})};
  r = validate(u);
  GPS_CHECK(r.status == Status::kOk && !r.complete);
  GPS_CHECK(pad(r, "f", "src") && pad(r, "f", "src")->unknown_data &&
            pad(r, "f", "src")->caps.empty());
  u.elements.push_back(el("v", "videotestsrc", {{"num-buffers", "5"}}));
  u.elements.push_back(el("k", "fakesink"));
  u.links = {ln("v", "src", "k", "sink")};
  r = validate(u, 5000);
  GPS_CHECK(r.status == Status::kOk && r.ms < 3000);
  GPS_CHECK(pad(r, "v", "src") && pad(r, "v", "src")->linked &&
            !pad(r, "v", "src")->unknown_data);

  std::puts(
      "-- a known file is not unknown; its caps are read at the end's "
      "fakesink");
  Plan k;
  k.elements = {el("f", "filesrc", {{"location", g_dir + "/av.avi"}})};
  r = validate(k);
  GPS_CHECK(pad(r, "f", "src") && !pad(r, "f", "src")->unknown_data &&
            pad(r, "f", "src")->caps == "video/x-msvideo");
}

void problems() {
  std::puts("-- wrong file, unknown factory");
  Plan w;
  w.elements = {
      el("src", "filesrc", {{"location", g_dir + "/does-not-exist.avi"}}),
      el("dm", "avidemux")};
  w.links = {ln("src", "src", "dm", "sink")};
  auto r = validate(w);
  GPS_CHECK(r.status == Status::kError && r.error_element == "src" &&
            contains(r.message, "No such file"));
  Plan x;
  x.elements = {el("v", "videotestsrc"), el("x", "no_such_factory_xyz")};
  x.links = {ln("v", "src", "x", "sink")};
  r = validate(x);
  GPS_CHECK(r.status == Status::kError && r.error_element == "x" &&
            contains(r.message, "no_such_factory_xyz") && r.pads.empty());

  std::puts(
      "-- pad-missing: answered at no-more-pads, and an Always name that does "
      "not exist");
  Plan m;
  m.elements = {
      el("file", "filesrc", {{"location", g_dir + "/video_only.avi"}}),
      el("dm", "avidemux"), el("q", "queue"), el("k", "fakesink")};
  m.links = {ln("file", "src", "dm", "sink"),
             ln("dm", "audio_%u#0", "q", "sink"), ln("q", "src", "k", "sink")};
  r = validate(m, 8000);
  GPS_CHECK(r.status == Status::kPadMissing && r.missing.size() == 1 &&
            r.ms < 3000);
  GPS_CHECK(!r.missing.empty() &&
            model::DisplayName(r.missing[0]) == "dm.audio_%u#0");
  GPS_CHECK(contains(r.message, "the plan needs pad dm.audio_%u#0"));
  Plan n;
  n.elements = {el("v", "videotestsrc", {{"num-buffers", "5"}}),
                el("k", "fakesink")};
  n.links = {ln("v", "nope", "k", "sink")};
  r = validate(n, 5000);
  GPS_CHECK(r.status == Status::kPadMissing && !r.missing.empty() &&
            model::DisplayName(r.missing[0]) == "v.nope");
}

void RefusedLinks() {
  std::puts(
      "-- refused: the pad stays free and gets an end; a waiting sink times "
      "out naming the refusal");
  Plan p;
  p.elements = {el("v", "videotestsrc", {{"num-buffers", "5"}}),
                el("k", "fakesink", {{"async", "false"}})};
  p.links = {ln("v", "src", "k", "sink", "audio/x-raw")};
  auto r = validate(p);
  GPS_CHECK(r.status == Status::kOk && !r.complete && r.refused.size() == 1);
  GPS_CHECK(!r.refused.empty() &&
            starts(RefusedText(r, 0), "v.src -> k.sink: ") &&
            contains(RefusedText(r, 0), "audio/x-raw"));
  GPS_CHECK(pad(r, "v", "src") && pad(r, "v", "src")->temporary_end &&
            starts(pad(r, "v", "src")->caps, "video/x-raw"));
  Plan s;
  s.elements = {el("v", "videotestsrc", {{"num-buffers", "5"}}),
                el("k", "fakesink")};
  s.links = {ln("v", "src", "k", "sink", "audio/x-raw")};
  r = validate(s, 1200);
  GPS_CHECK(r.status == Status::kTimeout && r.refused.size() == 1 &&
            contains(r.message, "refused link"));
  Plan t;
  t.elements = {el("v", "videotestsrc", {{"num-buffers", "5"}}),
                el("k", "fakesink", {{"async", "false"}})};
  t.links = {ln("v", "src", "k", "sink", "video/x-raw, width=(int")};
  r = validate(t);
  GPS_CHECK(r.refused.size() == 1 &&
            contains(RefusedText(r, 0), "cannot be read"));
  std::puts("-- a refused Request sink is released again");
  Plan m;
  m.elements = {el("a", "audiotestsrc", {{"num-buffers", "5"}}),
                el("mix", "compositor")};
  m.links = {ln("a", "src", "mix", "sink_%u")};
  r = validate(m, 1500);
  GPS_CHECK(r.refused.size() == 1);
  int mix_sinks = 0;
  for (const auto& pr : r.pads) mix_sinks += pr.element == "mix" && !pr.is_src;
  GPS_CHECK_EQ(mix_sinks, 0);
}

void TimingAndLive() {
  std::puts(
      "-- tee straight into two sinks times out; a queue per branch settles");
  Plan p;
  p.elements = {el("v", "videotestsrc", {{"num-buffers", "30"}}),
                el("t", "tee", {}, {{"src_%u", 2}}), el("k1", "fakesink"),
                el("k2", "fakesink")};
  p.links = {ln("v", "src", "t", "sink"), ln("t", "src_%u#0", "k1", "sink"),
             ln("t", "src_%u#1", "k2", "sink")};
  auto r = validate(p, 1500);
  GPS_CHECK(r.status == Status::kTimeout && r.ms >= 1500 && r.ms < 4500 &&
            !r.pads.empty());
  GPS_CHECK(contains(r.message, "1500"));
  p.elements.insert(p.elements.end(), {el("q1", "queue"), el("q2", "queue")});
  p.links = {ln("v", "src", "t", "sink"), ln("t", "src_%u#0", "q1", "sink"),
             ln("t", "src_%u#1", "q2", "sink"), ln("q1", "src", "k1", "sink"),
             ln("q2", "src", "k2", "sink")};
  r = validate(p, 5000);
  GPS_CHECK(r.status == Status::kOk && r.complete);

  std::puts("-- a live source waiting for input settles as ok");
  Plan u;
  u.elements = {el("u", "udpsrc", {{"port", "0"}}), el("k", "fakesink")};
  u.links = {ln("u", "src", "k", "sink")};
  r = validate(u, 6000);
  GPS_CHECK(r.status == Status::kOk && r.complete && r.ms < 4000);

  std::puts("-- cancel ends it at once with v2's words");
  engine::LocalEngine e;
  engine::CancelToken cancel;
  cancel.cancel();
  p.links.pop_back();
  r = e.validate(p, {600000, {}}, cancel);
  GPS_CHECK(r.status == Status::kError &&
            r.message ==
                "stopped before the pipeline settled, "
                "because the tool was asked to stop");

  std::puts("-- two validations in one process leak nothing into each other");
  Plan d;
  d.elements = {el("file", "filesrc", {{"location", g_dir + "/av.avi"}}),
                el("dm", "avidemux")};
  d.links = {ln("file", "src", "dm", "sink")};
  const auto first = validate(d);
  Plan o;
  o.elements = {el("v", "videotestsrc", {{"num-buffers", "3"}}),
                el("conv", "videoconvert")};
  o.links = {ln("v", "src", "conv", "sink")};
  const auto between = validate(o);
  const auto second = validate(d);
  GPS_CHECK(first.pads.size() == second.pads.size() &&
            !pad(second, "conv", "src") && !pad(between, "dm", "audio_%u#0"));
}

}  // namespace

int main(int argc, char** argv) {
  gst_init(&argc, &argv);
  const char* script = std::getenv("GPS_FIXTURES");
  char dir[] = "/tmp/gps-v3-validate-XXXXXX";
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
  problems();
  RefusedLinks();
  TimingAndLive();
  std::system(("rm -rf " + g_dir).c_str());
  return gps::testing::finish("validate_test");
}
