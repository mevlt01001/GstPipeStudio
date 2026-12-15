// validate_test.cc – the engine's validation contract: v2
// gstreamer/tests/update_test.cpp's scenarios, on the engine in this process.
// engine.supervisor (step 2d) must pass the same cases.
// SPDX-License-Identifier: MIT
#include <cstdio>
#include <cstdlib>
#include <string>

#include <gst/gst.h>

#include "engine/local/local.h"
#include "testing/check.h"

using namespace gps;
using gps::testing::contains;
using model::Plan;
using Status = engine::Report::Status;
using Presence = model::PadPresence;

namespace {

std::string g_dir;  // v2's fixtures: av.avi, video_only.avi, random.bin

Plan::Element el(const std::string& name, const std::string& factory,
                 std::map<std::string, std::string> props = {},
                 std::map<std::string, int> requestSrc = {}) {
  return {name, factory, std::move(props), std::move(requestSrc)};
}

Plan::Link ln(const std::string& src, const std::string& srcPad,
              const std::string& sink, const std::string& sinkPad,
              const std::string& caps = "",
              std::map<std::string, std::string> padProps = {}) {
  return {*model::srcFromText(src, srcPad),
          {sink, sinkPad},
          caps,
          std::move(padProps)};
}

std::string g_log;

engine::Report validate(const Plan& plan, long timeoutMs = 10000) {
  engine::LocalEngine e;
  engine::CancelToken cancel;
  g_log.clear();
  return e.validate(
      plan, {timeoutMs, [](const std::string& l) { g_log += l + "\n"; }},
      cancel);
}

const engine::PadReport* pad(const engine::Report& r,
                             const std::string& element,
                             const std::string& identity, bool src = true) {
  for (const auto& p : r.pads) {
    if (p.element == element && p.identity == identity && p.isSrc == src)
      return &p;
  }
  return nullptr;
}

bool starts(const std::string& text, const std::string& head) {
  return text.rfind(head, 0) == 0;
}

std::string refusedText(const engine::Report& r, size_t i) {
  const auto& f = r.refused.at(i);
  return model::displayName(f.src) + " -> " + model::displayName(f.sink) +
         ": " + f.reason;
}

void chainAndDemux() {
  std::puts("-- chain: a free src pad gets a temporary end and its caps");
  Plan p;
  p.elements = {el("src", "videotestsrc", {{"num-buffers", "5"}}),
                el("conv", "videoconvert")};
  p.links = {ln("src", "src", "conv", "sink")};
  auto r = validate(p);
  CHECK(r.status == Status::Ok);
  const auto* end = pad(r, "conv", "src");
  CHECK(end && end->temporaryEnd && !end->linked &&
        starts(end->caps, "video/x-raw") && end->presence == Presence::Always);
  CHECK(end && !end->allowedStructures.empty());
  CHECK(pad(r, "conv", "sink", false) && pad(r, "conv", "sink", false)->linked);
  CHECK(!r.complete);
  p.elements.push_back(el("out", "fakesink"));
  p.links.push_back(ln("conv", "src", "out", "sink"));
  r = validate(p);
  CHECK(r.status == Status::Ok && r.complete);
  CHECK(contains(g_log, "PLAYING"));

  std::puts("-- demux: Sometimes pads by template and ordinal");
  Plan d;
  d.elements = {el("file", "filesrc", {{"location", g_dir + "/av.avi"}}),
                el("dm", "avidemux")};
  d.links = {ln("file", "src", "dm", "sink")};
  r = validate(d);
  CHECK(r.status == Status::Ok);
  const auto* v = pad(r, "dm", "video_%u#0");
  CHECK(v && v->temporaryEnd && v->presence == Presence::Sometimes &&
        v->templateName == "video_%u" && starts(v->caps, "image/jpeg"));
  CHECK(pad(r, "dm", "audio_%u#0") &&
        starts(pad(r, "dm", "audio_%u#0")->caps, "audio/x-raw"));
  CHECK(contains(g_log, "temporary end"));
}

void requestPads() {
  std::puts(
      "-- tee requestSrc=2, then a compositor with two Request sinks, a caps "
      "choice and a pad property");
  Plan p;
  p.elements = {el("src", "videotestsrc", {{"num-buffers", "5"}}),
                el("t", "tee", {}, {{"src_%u", 2}})};
  p.links = {ln("src", "src", "t", "sink")};
  auto r = validate(p);
  CHECK(r.status == Status::Ok);
  CHECK(pad(r, "t", "src_%u#0") &&
        pad(r, "t", "src_%u#0")->presence == Presence::Request);
  CHECK(pad(r, "t", "src_%u#1") && !pad(r, "t", "src_%u#2"));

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
  CHECK(r.status == Status::Ok && r.complete && r.refused.empty());
  CHECK(pad(r, "b", "src") &&
        contains(pad(r, "b", "src")->caps, "width=(int)160"));
  int linkedSinks = 0;
  for (const auto& pr : r.pads)
    linkedSinks += pr.element == "mix" && !pr.isSrc && pr.linked &&
                   pr.identity == "sink_%u";
  CHECK_EQ(linkedSinks, 2);
  CHECK(contains(g_log, "::xpos = 50"));

  std::puts(
      "-- a tee without src pads: GStreamer's not-linked, nothing special");
  Plan none;
  none.elements = {el("src", "videotestsrc", {{"num-buffers", "5"}}),
                   el("t", "tee")};
  none.links = {ln("src", "src", "t", "sink")};
  r = validate(none);
  CHECK(r.status == Status::Error && r.errorElement == "src" &&
        contains(r.message, "not-linked"));
  CHECK(!r.diagnostics.empty() && r.diagnostics.front().element == "src");
}

void secondSinkAndUnknownData() {
  std::puts("-- a free second Always sink does not make a plan incomplete");
  Plan p;
  p.elements = {el("v", "videotestsrc", {{"num-buffers", "5"}}),
                el("ov", "cc708overlay"), el("out", "fakesink")};
  p.links = {ln("v", "src", "ov", "video_sink"),
             ln("ov", "src", "out", "sink")};
  auto r = validate(p);
  CHECK(r.status == Status::Ok && r.complete);
  CHECK(pad(r, "ov", "cc_sink", false) &&
        !pad(r, "ov", "cc_sink", false)->linked);

  std::puts("-- unknown data, alone and next to a healthy branch");
  Plan u;
  u.elements = {el("f", "filesrc", {{"location", g_dir + "/random.bin"}})};
  r = validate(u);
  CHECK(r.status == Status::Ok && !r.complete);
  CHECK(pad(r, "f", "src") && pad(r, "f", "src")->unknownData &&
        pad(r, "f", "src")->caps.empty());
  u.elements.push_back(el("v", "videotestsrc", {{"num-buffers", "5"}}));
  u.elements.push_back(el("k", "fakesink"));
  u.links = {ln("v", "src", "k", "sink")};
  r = validate(u, 5000);
  CHECK(r.status == Status::Ok && r.ms < 3000);
  CHECK(pad(r, "v", "src") && pad(r, "v", "src")->linked &&
        !pad(r, "v", "src")->unknownData);

  std::puts(
      "-- a known file is not unknown; its caps are read at the end's "
      "fakesink");
  Plan k;
  k.elements = {el("f", "filesrc", {{"location", g_dir + "/av.avi"}})};
  r = validate(k);
  CHECK(pad(r, "f", "src") && !pad(r, "f", "src")->unknownData &&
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
  CHECK(r.status == Status::Error && r.errorElement == "src" &&
        contains(r.message, "No such file"));
  Plan x;
  x.elements = {el("v", "videotestsrc"), el("x", "no_such_factory_xyz")};
  x.links = {ln("v", "src", "x", "sink")};
  r = validate(x);
  CHECK(r.status == Status::Error && r.errorElement == "x" &&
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
  CHECK(r.status == Status::PadMissing && r.missing.size() == 1 && r.ms < 3000);
  CHECK(!r.missing.empty() &&
        model::displayName(r.missing[0]) == "dm.audio_%u#0");
  CHECK(contains(r.message, "the plan needs pad dm.audio_%u#0"));
  Plan n;
  n.elements = {el("v", "videotestsrc", {{"num-buffers", "5"}}),
                el("k", "fakesink")};
  n.links = {ln("v", "nope", "k", "sink")};
  r = validate(n, 5000);
  CHECK(r.status == Status::PadMissing && !r.missing.empty() &&
        model::displayName(r.missing[0]) == "v.nope");
}

void refusedLinks() {
  std::puts(
      "-- refused: the pad stays free and gets an end; a waiting sink times "
      "out naming the refusal");
  Plan p;
  p.elements = {el("v", "videotestsrc", {{"num-buffers", "5"}}),
                el("k", "fakesink", {{"async", "false"}})};
  p.links = {ln("v", "src", "k", "sink", "audio/x-raw")};
  auto r = validate(p);
  CHECK(r.status == Status::Ok && !r.complete && r.refused.size() == 1);
  CHECK(!r.refused.empty() && starts(refusedText(r, 0), "v.src -> k.sink: ") &&
        contains(refusedText(r, 0), "audio/x-raw"));
  CHECK(pad(r, "v", "src") && pad(r, "v", "src")->temporaryEnd &&
        starts(pad(r, "v", "src")->caps, "video/x-raw"));
  Plan s;
  s.elements = {el("v", "videotestsrc", {{"num-buffers", "5"}}),
                el("k", "fakesink")};
  s.links = {ln("v", "src", "k", "sink", "audio/x-raw")};
  r = validate(s, 1200);
  CHECK(r.status == Status::Timeout && r.refused.size() == 1 &&
        contains(r.message, "refused link"));
  Plan t;
  t.elements = {el("v", "videotestsrc", {{"num-buffers", "5"}}),
                el("k", "fakesink", {{"async", "false"}})};
  t.links = {ln("v", "src", "k", "sink", "video/x-raw, width=(int")};
  r = validate(t);
  CHECK(r.refused.size() == 1 && contains(refusedText(r, 0), "cannot be read"));
  std::puts("-- a refused Request sink is released again");
  Plan m;
  m.elements = {el("a", "audiotestsrc", {{"num-buffers", "5"}}),
                el("mix", "compositor")};
  m.links = {ln("a", "src", "mix", "sink_%u")};
  r = validate(m, 1500);
  CHECK(r.refused.size() == 1);
  int mixSinks = 0;
  for (const auto& pr : r.pads) mixSinks += pr.element == "mix" && !pr.isSrc;
  CHECK_EQ(mixSinks, 0);
}

void timingAndLive() {
  std::puts(
      "-- tee straight into two sinks times out; a queue per branch settles");
  Plan p;
  p.elements = {el("v", "videotestsrc", {{"num-buffers", "30"}}),
                el("t", "tee", {}, {{"src_%u", 2}}), el("k1", "fakesink"),
                el("k2", "fakesink")};
  p.links = {ln("v", "src", "t", "sink"), ln("t", "src_%u#0", "k1", "sink"),
             ln("t", "src_%u#1", "k2", "sink")};
  auto r = validate(p, 1500);
  CHECK(r.status == Status::Timeout && r.ms >= 1500 && r.ms < 4500 &&
        !r.pads.empty());
  CHECK(contains(r.message, "1500"));
  p.elements.insert(p.elements.end(), {el("q1", "queue"), el("q2", "queue")});
  p.links = {ln("v", "src", "t", "sink"), ln("t", "src_%u#0", "q1", "sink"),
             ln("t", "src_%u#1", "q2", "sink"), ln("q1", "src", "k1", "sink"),
             ln("q2", "src", "k2", "sink")};
  r = validate(p, 5000);
  CHECK(r.status == Status::Ok && r.complete);

  std::puts("-- a live source waiting for input settles as ok");
  Plan u;
  u.elements = {el("u", "udpsrc", {{"port", "0"}}), el("k", "fakesink")};
  u.links = {ln("u", "src", "k", "sink")};
  r = validate(u, 6000);
  CHECK(r.status == Status::Ok && r.complete && r.ms < 4000);

  std::puts("-- cancel ends it at once with v2's words");
  engine::LocalEngine e;
  engine::CancelToken cancel;
  cancel.cancel();
  p.links.pop_back();
  r = e.validate(p, {600000, {}}, cancel);
  CHECK(r.status == Status::Error && r.message ==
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
  CHECK(first.pads.size() == second.pads.size() &&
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
      0)
    return 2;
  chainAndDemux();
  requestPads();
  secondSinkAndUnknownData();
  problems();
  refusedLinks();
  timingAndLive();
  std::system(("rm -rf " + g_dir).c_str());
  return gps::testing::finish("validate_test");
}
