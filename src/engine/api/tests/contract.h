// contract.h – the engine contract: the cases every Engine passes, wherever it
// runs. engine.local and engine.supervisor run it on their own engine. A test
// calls Prepare() before gst_init and before it makes an engine; tmp is a
// folder the cases may write files in.
// SPDX-License-Identifier: MIT
#ifndef GPS_ENGINE_API_TESTS_CONTRACT_H_
#define GPS_ENGINE_API_TESTS_CONTRACT_H_

#include <stdlib.h>
#include <sys/stat.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "engine/policy/policy.h"
#include "model/caps/caps.h"
#include "model/catalog/catalog.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "os/clock/clock.h"
#include "os/files/files.h"
#include "testing/check.h"

namespace gps::contract {

using End = engine::RunResult::End;
using gps::testing::Contains;
using model::Plan;

struct Collect : engine::RunObserver {
  std::vector<std::string> lines;
  std::vector<engine::MetricsSample> samples;
  bool done = false, late = false;  // late: a sample after the end
  void Log(const std::string& line) override { lines.push_back(line); }
  void Sample(const engine::MetricsSample& s) override {
    samples.push_back(s);
    late = late || done;
  }
  void Finished(const engine::RunResult&) override { done = true; }
};

// A registry file and a plugin folder of the test's own, in tmp: the user's are
// not touched.
inline void Prepare(const std::string& tmp) {
  GPS_CHECK(!gps::os::MakeFolder(tmp + "/plugins"));
  setenv("GST_REGISTRY_1_0", (tmp + "/registry.bin").c_str(), 1);
  setenv("GST_PLUGIN_PATH_1_0", (tmp + "/plugins").c_str(), 1);
}

// A plugin of testing/ ("sound"), as its file.
inline std::string TestPlugin(const std::string& name) {
  const char* folder = std::getenv("GPS_TEST_PLUGINS");
  GPS_CHECK(folder != nullptr);
  return std::string(folder ? folder : "") + "/libgpstest" + name + ".so";
}

inline void Drop(const std::string& file, const std::string& folder) {
  GPS_CHECK(!gps::os::CopyFile(
      file, folder + "/" + file.substr(file.rfind('/') + 1)));
}

inline bool Lists(engine::Catalog& catalog, const std::string& factory) {
  for (const auto& f : catalog.Factories()) {
    if (f.factory == factory) return true;
  }
  return false;
}

inline Plan::Element El(const std::string& name, const std::string& factory,
                        std::map<std::string, std::string> props = {},
                        std::map<std::string, int> request_src = {}) {
  return {name, factory, std::move(props), std::move(request_src)};
}

inline Plan::Link Ln(const std::string& src, const std::string& src_pad,
                     const std::string& sink, const std::string& sink_pad,
                     const std::string& caps = "",
                     std::map<std::string, std::string> pad_props = {}) {
  return {*model::SrcFromText(src, src_pad),
          {sink, sink_pad},
          caps,
          std::move(pad_props)};
}

inline engine::RunResult Run(engine::Engine& e, const Plan& plan,
                             const model::ParamValues& values = {},
                             std::int64_t timeout_ms = 0) {
  auto observer = std::make_shared<Collect>();
  auto handle = e.Run(plan, values, {timeout_ms}, observer);
  const auto r = handle.Wait();
  GPS_CHECK(observer->done);
  return r;
}

inline const char* Name(End e) {
  switch (e) {
    case End::kEos:
      return "eos";
    case End::kInterrupted:
      return "interrupted";
    case End::kTimeout:
      return "timeout";
    case End::kError:
      return "error";
    case End::kRefused:
      return "refused";
  }
  return "?";
}

inline std::int64_t FileSize(const std::string& path) {
  struct stat s{};
  return stat(path.c_str(), &s) == 0 ? static_cast<std::int64_t>(s.st_size)
                                     : -1;
}

inline const std::string kCaps =
    "video/x-raw, format=(string)I420, width=(int)16, height=(int)16";
inline const std::int64_t kFrame = 16 * 16 * 3 / 2;

inline Plan Recorder(const std::string& out, const std::string& frames,
                     bool live = false) {
  Plan p;
  p.elements = {
      El("src", "videotestsrc",
         {{"num-buffers", frames}, {"is-live", live ? "true" : "false"}}),
      El("out", "filesink", {{"location", out}})};
  p.links = {Ln("src", "src", "out", "sink", kCaps)};
  p.params = {{"frames", "src", "num-buffers"}, {"pattern", "src", "pattern"}};
  return p;
}

inline Plan Live(
    std::int64_t udp_port = 0) {  // a live source that never delivers
  Plan p;
  p.elements = {El("u", "udpsrc", {{"port", std::to_string(udp_port)}}),
                El("k", "fakesink")};
  p.links = {Ln("u", "src", "k", "sink")};
  return p;
}

// The step-1 run cases.
inline void RunCases(engine::Engine& e, const std::string& tmp) {
  const std::string out = tmp + "/a.raw";

  // run_eos: the plan's own values are used
  auto r = Run(e, Recorder(out, "3"));
  GPS_CHECK_EQ(std::string(Name(r.end)), std::string("eos"));
  GPS_CHECK_EQ(r.message, std::string(""));
  GPS_CHECK_EQ(FileSize(out), 3 * kFrame);

  // run_param: a run-time value wins; run_bad_value: refused, and why
  r = Run(e, Recorder(out, "1000000"), {{"frames", "5"}, {"pattern", "ball"}});
  GPS_CHECK(r.end == End::kEos && FileSize(out) == 5 * kFrame);
  r = Run(e, Recorder(out, "3"), {{"frames", "abc"}});
  GPS_CHECK(r.end == End::kError &&
            Contains(r.message, "src.num-buffers: 'abc' is not valid, ") &&
            r.element == "src");
  r = Run(e, Recorder(out, "3"), {{"nope", "1"}});
  GPS_CHECK(r.end == End::kError &&
            Contains(r.message, "unknown parameter: nope"));

  // run_stop: a live run stopped ends as interrupted, quickly, with whole
  // frames in the file
  {
    auto observer = std::make_shared<Collect>();
    auto handle = e.Run(Recorder(out, "-1", true), {}, {}, observer);
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    const gps::os::Moment begin = gps::os::Now();
    handle.Stop();
    r = handle.Wait();
    const double took = gps::os::MsSince(begin);
    GPS_CHECK_EQ(std::string(Name(r.end)), std::string("interrupted"));
    GPS_CHECK(took < 2000);
    GPS_CHECK(FileSize(out) > 0 && FileSize(out) % kFrame == 0);
    GPS_CHECK(!observer->lines.empty());
  }

  // finished: what was on its way when a run is stopped still gets into the
  // file, however long that takes; stopped again, it is cut off and says so
  for (const bool again : {false, true}) {
    Plan slow = Recorder(out, "-1", true);
    slow.elements.push_back(El("q", "queue"));
    slow.elements.push_back(El("slow", "identity", {{"sleep-time", "80000"}}));
    slow.links = {Ln("src", "src", "q", "sink", kCaps + ",framerate=100/1"),
                  Ln("q", "src", "slow", "sink"),
                  Ln("slow", "src", "out", "sink")};
    auto observer = std::make_shared<Collect>();
    auto handle = e.Run(slow, {}, {}, observer);
    std::this_thread::sleep_for(std::chrono::milliseconds(700));
    const gps::os::Moment begin = gps::os::Now();
    handle.Stop();
    if (again) {
      std::this_thread::sleep_for(std::chrono::milliseconds(300));
      handle.Stop();
    }
    r = handle.Wait();
    const double took = gps::os::MsSince(begin);
    GPS_CHECK_EQ(std::string(Name(r.end)), std::string("interrupted"));
    GPS_CHECK_EQ(Contains(r.message, "cut off before its end"), again);
    GPS_CHECK(again ? took < 1500 : took > engine::policy::kEosWaitMs);
    GPS_CHECK(again || FileSize(out) > 30 * kFrame);
  }

  // run_timeout
  r = Run(e, Recorder(out, "-1", true), {}, 700);
  GPS_CHECK_EQ(std::string(Name(r.end)), std::string("timeout"));
  GPS_CHECK(r.ms >= 700 && r.ms < 4000);

  // stop_during_async: a live source that never delivers: no EOS is sent, the
  // run still ends at once
  {
    Plan p;
    p.elements = {El("u", "udpsrc", {{"port", "0"}}), El("k", "fakesink")};
    p.links = {Ln("u", "src", "k", "sink")};
    r = Run(e, p, {}, 300);
    GPS_CHECK_EQ(std::string(Name(r.end)), std::string("timeout"));
    GPS_CHECK(r.ms < 1500);
  }

  // stop_what_repeats: imagefreeze gives its one picture for ever, and its
  // input ended long ago
  {
    Plan p;
    p.elements = {El("v", "videotestsrc", {{"num-buffers", "1"}}),
                  El("i", "imagefreeze"), El("k", "fakesink")};
    p.links = {Ln("v", "src", "i", "sink"), Ln("i", "src", "k", "sink")};
    r = Run(e, p, {}, 300);
    GPS_CHECK_EQ(std::string(Name(r.end)), std::string("timeout"));
    GPS_CHECK_EQ(r.message, std::string());
    GPS_CHECK(r.ms < 1500);
  }

  // stop_what_plays_on: the source has ended, seconds of sound wait to be
  // played. Nobody waits for them; the file beside it is complete.
  {
    Plan p;
    const std::map<std::string, std::string> holds_all = {
        {"max-size-buffers", "0"},
        {"max-size-bytes", "0"},
        {"max-size-time", "0"}};
    p.elements = {El("a", "audiotestsrc", {{"num-buffers", "600"}}),
                  El("t", "tee", {}, {{"src_%u", 2}}),
                  El("q1", "queue", holds_all),
                  El("f", "filesink", {{"location", out}}),
                  El("q2", "queue", holds_all),
                  El("k", "fakesink", {{"sync", "true"}})};
    p.links = {Ln("a", "src", "t", "sink"), Ln("t", "src_%u#0", "q1", "sink"),
               Ln("q1", "src", "f", "sink"), Ln("t", "src_%u#1", "q2", "sink"),
               Ln("q2", "src", "k", "sink")};
    r = Run(e, p, {}, 500);
    GPS_CHECK_EQ(std::string(Name(r.end)), std::string("timeout"));
    GPS_CHECK_EQ(r.message, std::string());
    GPS_CHECK(r.ms < 5000);
    GPS_CHECK_EQ(FileSize(out), 600L * 1024 * 2);
  }

  // stop_before_it_came: what reads a source that has given nothing yet calls
  // the end an error; it is only the end.
  {
    Plan p;
    p.elements = {El("a", "audiotestsrc"), El("s", "appsrc"),
                  El("w", "wavparse"), El("m", "audiomixer"),
                  El("k", "fakesink")};
    p.links = {Ln("a", "src", "m", "sink_%u"), Ln("s", "src", "w", "sink"),
               Ln("w", "src", "m", "sink_%u"), Ln("m", "src", "k", "sink")};
    r = Run(e, p, {}, 500);
    GPS_CHECK_EQ(std::string(Name(r.end)), std::string("timeout"));
    GPS_CHECK(r.ms < 5000);

    // Nor is it known then which pads would have come.
    p.elements = {El("s", "appsrc"), El("d", "decodebin"), El("k", "fakesink")};
    p.links = {Ln("s", "src", "d", "sink"), Ln("d", "src_%u#0", "k", "sink")};
    r = Run(e, p, {}, 500);
    GPS_CHECK_EQ(std::string(Name(r.end)) + r.message, std::string("timeout"));
  }

  // run_unknown_factory
  {
    Plan p;
    p.elements = {El("x", "no_such_factory_xyz")};
    r = Run(e, p);
    GPS_CHECK(r.end == End::kError && r.element == "x" &&
              r.absent.size() == 1 &&
              r.absent[0].element == "no_such_factory_xyz" &&
              Contains(r.message, "no element no_such_factory_xyz"));
  }

  // run_free_src, run_link_refused
  {
    Plan p;
    p.elements = {El("v", "videotestsrc", {{"num-buffers", "3"}}),
                  El("c", "videoconvert")};
    p.links = {Ln("v", "src", "c", "sink")};
    r = Run(e, p);
    GPS_CHECK(r.end == End::kRefused && Contains(r.message, "c.src"));
    p.elements = {El("a", "audiotestsrc", {{"num-buffers", "3"}}),
                  El("k", "fakesink")};
    p.links = {Ln("a", "src", "k", "sink", "video/x-raw")};
    r = Run(e, p);
    GPS_CHECK(r.end == End::kRefused &&
              Contains(r.message, "a.src -> k.sink was refused"));
  }

  // run_request_pads, run_sinkpad_props
  {
    Plan p;
    p.elements = {El("v", "videotestsrc", {{"num-buffers", "3"}}),
                  El("t", "tee", {}, {{"src_%u", 2}}),
                  El("q1", "queue"),
                  El("q2", "queue"),
                  El("mix", "compositor"),
                  El("k", "fakesink")};
    p.links = {Ln("v", "src", "t", "sink"),
               Ln("t", "src_%u#0", "q1", "sink"),
               Ln("t", "src_%u#1", "q2", "sink"),
               Ln("q1", "src", "mix", "sink_%u", "", {{"xpos", "20"}}),
               Ln("q2", "src", "mix", "sink_%u"),
               Ln("mix", "src", "k", "sink")};
    r = Run(e, p);
    GPS_CHECK_EQ(std::string(Name(r.end)), std::string("eos"));
    p.links[3].sink_pad_props = {{"xpos", "wide"}};
    r = Run(e, p);
    GPS_CHECK(r.end == End::kError &&
              Contains(r.message, "mix.sink_%u::xpos: 'wide' is not valid"));
  }

  // run_sometimes_pad, run_missing_sometimes
  {
    const std::string wav = tmp + "/a.wav";
    Plan w;
    w.elements = {El("a", "audiotestsrc", {{"num-buffers", "5"}}),
                  El("e", "wavenc"), El("f", "filesink", {{"location", wav}})};
    w.links = {Ln("a", "src", "e", "sink"), Ln("e", "src", "f", "sink")};
    GPS_CHECK(Run(e, w).end == End::kEos);

    Plan p;
    p.elements = {El("f", "filesrc", {{"location", wav}}),
                  El("dm", "decodebin"), El("k", "fakesink")};
    p.links = {Ln("f", "src", "dm", "sink"), Ln("dm", "src_%u#0", "k", "sink")};
    r = Run(e, p);
    GPS_CHECK_EQ(std::string(Name(r.end)), std::string("eos"));
    p.elements.push_back(El("k2", "fakesink"));
    p.links.push_back(Ln("dm", "src_%u#1", "k2", "sink"));
    r = Run(e, p, {}, 5000);
    GPS_CHECK(r.end == End::kError && Contains(r.message, "dm.src_1") &&
              r.element == "dm");
    if (!Contains(r.message, "dm.src_%u#1")) {
      std::printf("   missing: %s %s\n", Name(r.end), r.message.c_str());
    }
    std::remove(wav.c_str());
  }

  // run_unsaid_template: oggdemux does not say which template its pad is from,
  // and names it after a number in the file. A file from before 1.0 has that
  // name.
  {
    const std::string ogg = tmp + "/a.ogg";
    Plan w;
    w.elements = {El("a", "audiotestsrc", {{"num-buffers", "5"}}),
                  El("c", "audioconvert"), El("e", "vorbisenc"),
                  El("m", "oggmux"), El("f", "filesink", {{"location", ogg}})};
    w.links = {Ln("a", "src", "c", "sink"), Ln("c", "src", "e", "sink"),
               Ln("e", "src", "m", "audio_%u"), Ln("m", "src", "f", "sink")};
    GPS_CHECK(Run(e, w).end == End::kEos);
    const std::string bytes = gps::os::ReadFile(ogg).value_or("");
    GPS_CHECK(bytes.size() > 18);
    if (bytes.size() > 18) {
      char pad[32];  // an Ogg page has its stream's number at byte 14
      std::snprintf(pad, sizeof pad, "src_%02x%02x%02x%02x#0",
                    static_cast<unsigned char>(bytes[17]),
                    static_cast<unsigned char>(bytes[16]),
                    static_cast<unsigned char>(bytes[15]),
                    static_cast<unsigned char>(bytes[14]));
      for (const std::string& name :
           {std::string("src_%08x#0"), std::string(pad)}) {
        Plan p;
        p.elements = {El("f", "filesrc", {{"location", ogg}}),
                      El("d", "oggdemux"), El("v", "vorbisdec"),
                      El("k", "fakesink")};
        p.links = {Ln("f", "src", "d", "sink"), Ln("d", name, "v", "sink"),
                   Ln("v", "src", "k", "sink")};
        r = Run(e, p);
        GPS_CHECK_EQ(std::string(Name(r.end)) + r.message, std::string("eos"));
      }
    }
    std::remove(ogg.c_str());
  }

  // run_error_attribution
  {
    Plan p;
    p.elements = {El("file", "filesrc", {{"location", "/nonexistent/x.avi"}}),
                  El("k", "fakesink")};
    p.links = {Ln("file", "src", "k", "sink")};
    r = Run(e, p);
    GPS_CHECK(r.end == End::kError && r.message.rfind("file: ", 0) == 0 &&
              r.element == "file");
  }

  std::remove(out.c_str());
}

// What a stop leaves: files that are whole, and errors that are still told.
inline void EndingCases(engine::Engine& e, const std::string& tmp) {
  std::puts("-- a stop, and what it leaves");
  // A file that cannot be written is told, however soon the stop comes.
  Plan p;
  p.elements = {El("v", "videotestsrc", {{"num-buffers", "100"}}),
                El("f", "filesink", {{"location", "/nonexistent/x"}})};
  p.links = {Ln("v", "src", "f", "sink")};
  auto r = Run(e, p, {}, 1);
  GPS_CHECK(r.end == End::kError && r.element == "f" &&
            Contains(r.message, "Could not open file"));

  // The background stays behind the film until the film has ended. The film's
  // queue is full at the stop: the mixer behind it is slow.
  const std::string raw = tmp + "/mixed.raw";
  const std::string small = "video/x-raw,width=16,height=16,framerate=25/1";
  p = {};
  p.elements = {
      El("back", "videotestsrc", {{"num-buffers", "1"}, {"pattern", "white"}}),
      El("again", "imagefreeze"),
      El("film", "videotestsrc", {{"pattern", "black"}}),
      El("q", "queue", {{"max-size-buffers", "40"}}),
      El("mix", "compositor", {{"background", "black"}}),
      El("slow", "identity", {{"sleep-time", "5000"}}),
      El("f", "filesink", {{"location", raw}})};
  p.links = {
      Ln("back", "src", "again", "sink", "video/x-raw,width=32,height=32"),
      Ln("again", "src", "mix", "sink_%u"),
      Ln("film", "src", "q", "sink", small),
      Ln("q", "src", "mix", "sink_%u"),
      Ln("mix", "src", "slow", "sink",
         "video/x-raw,format=RGB,width=32,height=32"),
      Ln("slow", "src", "f", "sink")};
  r = Run(e, p, {}, 700);
  GPS_CHECK_EQ(std::string(Name(r.end)) + r.message, std::string("timeout"));
  const std::string bytes = gps::os::ReadFile(raw).value_or("");
  constexpr std::size_t kMixed = 32 * 32 * 3;
  GPS_CHECK(bytes.size() > 40 * kMixed && bytes.size() % kMixed == 0);
  int without = 0;
  for (std::size_t at = kMixed; at <= bytes.size(); at += kMixed) {
    if (static_cast<unsigned char>(bytes[at - 1]) < 200) ++without;
  }
  GPS_CHECK_EQ(without, 0);
  std::remove(raw.c_str());

  // A writer that keeps all until the end: nothing comes to the file, but what
  // is before it still works.
  const std::string whole = tmp + "/whole.mp4";
  p = {};
  p.elements = {El("v", "videotestsrc"),
                El("q", "queue", {{"max-size-buffers", "16"}}),
                El("slow", "identity", {{"sleep-time", "200000"}}),
                El("j", "jpegenc"),
                El("m", "qtmux", {{"faststart", "true"}}),
                El("f", "filesink", {{"location", whole}})};
  p.links = {Ln("v", "src", "q", "sink"), Ln("q", "src", "slow", "sink"),
             Ln("slow", "src", "j", "sink"), Ln("j", "src", "m", "video_%u"),
             Ln("m", "src", "f", "sink")};
  r = Run(e, p, {}, 500);
  GPS_CHECK_EQ(std::string(Name(r.end)) + r.message, std::string("timeout"));
  GPS_CHECK(Contains(gps::os::ReadFile(whole).value_or(""), "moov"));
  std::remove(whole.c_str());
}

// The registry's questions and validation.
inline void CatalogCases(engine::Engine& e) {
  std::puts("-- catalog");
  const auto all = e.Factories();
  bool fakesink = false;
  for (const auto& f : all) fakesink |= f.factory == "fakesink" && f.is_sink;
  GPS_CHECK(fakesink);
  GPS_CHECK(e.Version().plugins.elements == static_cast<int>(all.size()));
  auto info = e.Factory("tee");
  GPS_CHECK(std::holds_alternative<model::FactoryInfo>(info) &&
            !std::get<model::FactoryInfo>(info).pad_templates.empty());
  auto none = e.Factory("no_such_factory_xyz");
  GPS_CHECK(
      std::holds_alternative<std::string>(none) &&
      Contains(std::get<std::string>(none), "no element no_such_factory_xyz"));
  auto sinks = e.Compatible("audio/x-raw");
  GPS_CHECK(std::holds_alternative<std::vector<std::string>>(sinks) &&
            !std::get<std::vector<std::string>>(sinks).empty());
  auto caps = e.Caps("video/x-raw,width=3");
  GPS_CHECK(std::holds_alternative<model::ParsedCaps>(caps) &&
            std::get<model::ParsedCaps>(caps).text ==
                "video/x-raw, width=(int)3");
  GPS_CHECK(std::holds_alternative<std::string>(e.Caps("%%%")));
}

inline void ValidateCases(engine::Engine& e) {
  using Status = engine::Report::Status;
  std::puts("-- validate");
  Plan open;  // a free src pad gets a temporary end and its caps
  open.elements = {El("v", "videotestsrc", {{"num-buffers", "3"}})};
  std::vector<std::string> said;
  engine::CancelToken never;
  auto r = e.Validate(
      open, {0, [&](const std::string& l) { said.push_back(l); }}, never);
  GPS_CHECK(r.status == Status::kOk && r.pads.size() == 1 &&
            r.pads[0].temporary_end && Contains(r.pads[0].caps, "video/x-raw"));
  GPS_CHECK(!r.complete && !said.empty());
  Plan bad;
  bad.elements = {El("x", "no_such_factory_xyz")};
  r = e.Validate(bad, {}, never);
  GPS_CHECK(r.status == Status::kError && r.error_element == "x");

  r = e.Validate(
      Live(), {300, {}},
      never);  // a live source that never delivers: the timeout ends it
  GPS_CHECK(r.status == Status::kTimeout && r.ms < 1500);
  GPS_CHECK(!r.error_element.empty() && Contains(r.message, " in 0.3 s"));

  engine::CancelToken cancel;
  std::thread asker([&] {
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    cancel.Cancel();
  });
  const gps::os::Moment begin = gps::os::Now();
  r = e.Validate(Live(), {5000, {}}, cancel);
  const double took = gps::os::MsSince(begin);
  asker.join();
  GPS_CHECK(r.status == Status::kError && Contains(r.message, "asked to stop"));
  GPS_CHECK(took < 800);  // cancelled after 300 ms; within 500 ms of that
  if (!(took < 800)) std::printf("   cancel took %.0f ms\n", took);
}

// Samples of a run that is measured.
inline void MetricsCases(engine::Engine& e) {
  std::puts("-- samples");
  auto measured = [&](const Plan& plan, std::int64_t timeout_ms, bool measure,
                      Collect& seen) {
    auto handle = e.Run(plan, {}, {timeout_ms, measure},
                        std::shared_ptr<Collect>(&seen, [](Collect*) {}));
    return handle.Wait();
  };
  Plan ten;
  ten.elements = {El("v", "videotestsrc", {{"num-buffers", "10"}}),
                  El("i", "identity"), El("k", "fakesink")};
  ten.links = {Ln("v", "src", "i", "sink"), Ln("i", "src", "k", "sink")};
  {
    Collect seen;
    GPS_CHECK(measured(ten, 0, true, seen).end == End::kEos);
    GPS_CHECK(!seen.samples.empty() && seen.done && !seen.late);
    std::uint64_t out = 0, passed = 0;
    for (const auto& s : seen.samples) {
      GPS_CHECK(s.elements.size() == 3 && s.elements[0].element == "v" &&
                s.elements[2].element == "k");
      out += s.elements[0].output_buffers;
      passed += s.elements[1].input_buffers;
    }
    GPS_CHECK(out == 10 && passed == 10);
    GPS_CHECK(!seen.samples.empty() &&
              seen.samples.back().elements[0].queue_ms <
                  0);  // unknown stays unknown
  }
  {
    Collect seen;
    GPS_CHECK(measured(ten, 0, false, seen).end == End::kEos);
    GPS_CHECK(seen.samples.empty());
  }
  {  // a live run: a sample every 250 ms and one at the end
    Plan p = ten;
    p.elements[0].props = {{"is-live", "true"}};
    Collect seen;
    GPS_CHECK(measured(p, 900, true, seen).end == End::kTimeout);
    GPS_CHECK(seen.samples.size() >= 3);
    bool age = false;
    for (const auto& s : seen.samples) age = age || s.elements[0].age_ms >= 0;
    GPS_CHECK(age);
    for (size_t i = 1; i < seen.samples.size(); ++i) {
      GPS_CHECK(seen.samples[i].elapsed_ms > seen.samples[i - 1].elapsed_ms);
    }
  }
  {  // refused while it runs: what was measured until then is still told
    Plan p;
    p.elements = {El("a", "audiotestsrc", {{"num-buffers", "5"}}),
                  El("w", "wavenc"), El("d", "decodebin")};
    p.links = {Ln("a", "src", "w", "sink"), Ln("w", "src", "d", "sink")};
    Collect seen;
    GPS_CHECK(measured(p, 5000, true, seen).end == End::kRefused);
    GPS_CHECK(!seen.samples.empty() && !seen.late);
  }
}

// A description imported; the plan it gives is one the same engine
// accepts.
inline void ImportCases(engine::Engine& e) {
  std::puts("-- import");
  auto imported = [&](const std::string& text, std::int64_t probe_ms) {
    auto r = e.Import(text, probe_ms, engine::CancelToken{});
    if (auto* why = std::get_if<std::string>(&r)) {
      std::printf("   %s -> %s\n", text.c_str(), why->c_str());
    }
    GPS_CHECK(std::holds_alternative<model::Imported>(r));
    return std::holds_alternative<model::Imported>(r)
               ? std::get<model::Imported>(r)
               : model::Imported{};
  };
  auto why = [&](const std::string& text, std::int64_t probe_ms) {
    auto r = e.Import(text, probe_ms, engine::CancelToken{});
    return std::holds_alternative<std::string>(r) ? std::get<std::string>(r)
                                                  : "";
  };
  engine::CancelToken cancel;
  std::thread asker([&] {
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    cancel.Cancel();
  });
  const gps::os::Moment begin = gps::os::Now();
  const auto cancelled = e.Import(
      "videotestsrc is-live=true ! decodebin ! fakesink", 10'000, cancel);
  const double took = gps::os::MsSince(begin);
  asker.join();
  GPS_CHECK(std::holds_alternative<std::string>(cancelled) &&
            std::get<std::string>(cancelled) == engine::kCancelled);
  GPS_CHECK(took < 1500);
  if (!(took < 1500)) std::printf("   cancel took %.0f ms\n", took);
  for (const char* text :
       {"videotestsrc is-live=true ! queue name=cam.0 ! fakesink sync=false",
        "videotestsrc is-live=true ! tee name=t t. ! queue ! fakesink "
        "sync=false t. ! queue ! fakesink sync=false",
        "videotestsrc num-buffers=30 ! jpegenc ! decodebin ! fakesink "
        "sync=false",
        "audiotestsrc num-buffers=5 ! audioconvert ! alawenc ! flvmux name=mux "
        "! fakesink sync=false"}) {
    const auto r = e.Validate(imported(text, 2000).plan, {5000, {}},
                              engine::CancelToken{});
    if (!r.complete) std::printf("   %s: %s\n", text, r.message.c_str());
    GPS_CHECK(r.status == engine::Report::Status::kOk && r.complete);
  }
  std::string mixer = "compositor name=mix ! fakesink sync=false";
  for (int i = 0; i < 6; ++i) {
    mixer += " videotestsrc num-buffers=3 pattern=" + std::to_string(i) +
             " ! mix.sink_" + std::to_string(i);
  }
  const auto mixed = imported(mixer, 0);
  GPS_CHECK(mixed.plan.elements.size() == 8 && mixed.plan.links.size() == 7 &&
            mixed.next == 8 && mixed.request_sink.size() == 1);
  for (size_t i = 0; i < 6 && i < mixed.plan.links.size(); ++i) {
    GPS_CHECK(mixed.plan.links[i].src.element ==
                  "videotestsrc_" + std::to_string(i) &&
              mixed.plan.links[i].sink.name == "sink_%u");
  }
  GPS_CHECK(Run(e, mixed.plan, {}, 10000).end == End::kEos);
  const auto unknown = imported("no_such_element_xyz ! fakesink", 0);
  GPS_CHECK(unknown.plan.links.size() == 1 &&
            unknown.not_installed ==
                std::vector<std::string>{"no_such_element_xyz"});
  // Pictures into a decoder for JPEG: there to be looked at, not refused.
  const auto wrong = imported("videotestsrc ! jpegdec ! fakesink", 0);
  GPS_CHECK(wrong.as_written && wrong.not_installed.empty() &&
            wrong.plan.links.size() == 2 && !wrong.warnings.empty() &&
            Contains(wrong.warnings.front(), "could not link"));
  GPS_CHECK(Contains(why("queue name=q ! identity ! q.", 0), "cycle"));
  for (long bad : {-1L, 10001L}) {
    GPS_CHECK(
        Contains(why("videotestsrc ! fakesink", bad), "probe time must be"));
  }
}

// A check and an import leave every file as it is; the same pipeline run for
// real writes there.
inline void NothingIsWrittenCases(engine::Engine& e, const std::string& tmp) {
  std::puts("-- a check and an import write nothing");
  const std::string in = tmp + "/kept", bytes = "someone's film";
  GPS_CHECK(!gps::os::MakeFolder(in));
  const std::string picture =
      "videotestsrc num-buffers=20 ! video/x-raw,width=64,height=48 ! ";
  const struct {
    std::string text, file;
  } cases[] = {
      {picture + "filesink location=" + in + "/film", "film"},
      {picture + "multifilesink location=" + in + "/film%d", "film0"},
      {picture + "jpegenc ! splitmuxsink muxer-factory=qtmux location=" + in +
           "/film%d",
       "film0"},
      {"audiotestsrc num-buffers=20 ! opusenc ! hlssink2 "
       "location=" +
           in + "/piece%d playlist-location=" + in + "/film",
       "film"}};
  for (const auto& c : cases) {
    GPS_CHECK(!gps::os::WriteFileAtomic(in + "/" + c.file, bytes));
    const auto untouched = [&] {
      return gps::os::ReadFile(in + "/" + c.file) == bytes &&
             gps::os::FilesIn(in, "").size() == 1;
    };
    // decodebin, so that the import plays it to find the late pad
    const auto imported = e.Import(
        "videotestsrc num-buffers=5 ! jpegenc ! decodebin ! fakesink "
        "sync=false " +
            c.text,
        2000, engine::CancelToken{});
    GPS_CHECK(untouched());
    GPS_CHECK(std::holds_alternative<model::Imported>(imported));
    if (!std::holds_alternative<model::Imported>(imported)) {
      std::printf("   %s: %s\n", c.text.c_str(),
                  std::get<std::string>(imported).c_str());
      continue;
    }
    const Plan& plan = std::get<model::Imported>(imported).plan;
    const auto r = e.Validate(plan, {8000, {}}, engine::CancelToken{});
    GPS_CHECK(r.status == engine::Report::Status::kOk);
    if (!r.message.empty()) std::printf("   %s\n", r.message.c_str());
    GPS_CHECK(untouched());
    GPS_CHECK(Run(e, plan, {}, 20000).end == End::kEos);
    GPS_CHECK(!untouched());
    for (const std::string& f : gps::os::FilesIn(in, "")) gps::os::Remove(f);
  }
}

// A plugin dropped in a searched folder is known after Refresh().
inline void RefreshCases(engine::Engine& e, const std::string& tmp) {
  std::puts("-- refresh");
  Plan p;
  p.elements = {El("v", "videotestsrc", {{"num-buffers", "3"}}),
                El("x", "gpstestsound"), El("k", "fakesink")};
  p.links = {Ln("v", "src", "x", "sink"), Ln("x", "src", "k", "sink")};
  GPS_CHECK(!Lists(e, "gpstestsound"));
  GPS_CHECK(e.Validate(p, {}, engine::CancelToken{}).error_element == "x");
  Drop(TestPlugin("sound"), tmp + "/plugins");
  e.Refresh();
  GPS_CHECK(Lists(e, "gpstestsound"));
  GPS_CHECK(
      std::holds_alternative<model::FactoryInfo>(e.Factory("gpstestsound")));
  GPS_CHECK(e.Validate(p, {}, engine::CancelToken{}).status ==
            engine::Report::Status::kOk);
  GPS_CHECK(Run(e, p).end == End::kEos);

  // An element that does not start, and says nothing: it is named.
  p.elements[1].props["at-start"] = "refuses";
  const auto run = Run(e, p);
  GPS_CHECK(run.end == End::kError && run.element == "x" &&
            Contains(run.message, "does not say why"));
  const auto checked = e.Validate(p, {}, engine::CancelToken{});
  GPS_CHECK_EQ(checked.message, run.message);
  GPS_CHECK_EQ(checked.error_element, std::string("x"));
}

// Everything; the caller finishes with gps::testing::finish.
inline void EngineContract(engine::Engine& e, const std::string& tmp) {
  RunCases(e, tmp);
  EndingCases(e, tmp);
  CatalogCases(e);
  ValidateCases(e);
  MetricsCases(e);
  ImportCases(e);
  NothingIsWrittenCases(e, tmp);
  RefreshCases(e, tmp);
}

}  // namespace gps::contract

#endif  // GPS_ENGINE_API_TESTS_CONTRACT_H_
