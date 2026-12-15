// contract.h – the engine contract: the cases every Engine passes, wherever it
// runs (docs/v3/step1-engine-core.md §12, step2-isolation-validation.md §8).
// engine.local and engine.supervisor run it on their own engine. A test calls
// prepare() before gst_init and before it makes an engine; tmp is a folder the
// cases may write files in.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_ENGINE_API_TESTS_CONTRACT_H_
#define GPS_V3_ENGINE_API_TESTS_CONTRACT_H_

#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <thread>

#include "engine/api/api.h"
#include "testing/check.h"

namespace gps::contract {

using End = engine::RunResult::End;
using gps::testing::contains;
using model::Plan;

struct Collect : engine::RunObserver {
  std::vector<std::string> lines;
  std::vector<engine::MetricsSample> samples;
  bool done = false, late = false;  // late: a sample after the end
  void log(const std::string& line) override { lines.push_back(line); }
  void sample(const engine::MetricsSample& s) override {
    samples.push_back(s);
    late = late || done;
  }
  void finished(const engine::RunResult&) override { done = true; }
};

// A registry file and a plugin folder of the test's own, in tmp: the user's are
// not touched.
inline void prepare(const std::string& tmp) {
  std::filesystem::create_directories(tmp + "/plugins");
  setenv("GST_REGISTRY_1_0", (tmp + "/registry.bin").c_str(), 1);
  setenv("GST_PLUGIN_PATH_1_0", (tmp + "/plugins").c_str(), 1);
}

// A plugin of testing/ ("sound"), as its file.
inline std::string testPlugin(const std::string& name) {
  const char* folder = std::getenv("GPS_TEST_PLUGINS");
  CHECK(folder != nullptr);
  return std::string(folder ? folder : "") + "/libgpstest" + name + ".so";
}

inline void drop(const std::string& file, const std::string& folder) {
  std::filesystem::copy_file(
      file, folder + "/" + std::filesystem::path(file).filename().string());
}

inline bool lists(engine::Catalog& catalog, const std::string& factory) {
  for (const auto& f : catalog.factories())
    if (f.factory == factory) return true;
  return false;
}

inline Plan::Element el(const std::string& name, const std::string& factory,
                        std::map<std::string, std::string> props = {},
                        std::map<std::string, int> requestSrc = {}) {
  return {name, factory, std::move(props), std::move(requestSrc)};
}

inline Plan::Link ln(const std::string& src, const std::string& srcPad,
                     const std::string& sink, const std::string& sinkPad,
                     const std::string& caps = "",
                     std::map<std::string, std::string> padProps = {}) {
  return {*model::srcFromText(src, srcPad),
          {sink, sinkPad},
          caps,
          std::move(padProps)};
}

inline engine::RunResult run(engine::Engine& e, const Plan& plan,
                             const model::ParamValues& values = {},
                             long timeoutMs = 0) {
  auto observer = std::make_shared<Collect>();
  auto handle = e.run(plan, values, {timeoutMs}, observer);
  const auto r = handle.wait();
  CHECK(observer->done);
  return r;
}

inline const char* name(End e) {
  switch (e) {
    case End::Eos:
      return "eos";
    case End::Interrupted:
      return "interrupted";
    case End::Timeout:
      return "timeout";
    case End::Error:
      return "error";
    case End::Refused:
      return "refused";
  }
  return "?";
}

inline long fileSize(const std::string& path) {
  struct stat s{};
  return stat(path.c_str(), &s) == 0 ? static_cast<long>(s.st_size) : -1;
}

inline const std::string kCaps =
    "video/x-raw, format=(string)I420, width=(int)16, height=(int)16";
inline const long kFrame = 16 * 16 * 3 / 2;

inline Plan recorder(const std::string& out, const std::string& frames,
                     bool live = false) {
  Plan p;
  p.elements = {
      el("src", "videotestsrc",
         {{"num-buffers", frames}, {"is-live", live ? "true" : "false"}}),
      el("out", "filesink", {{"location", out}})};
  p.links = {ln("src", "src", "out", "sink", kCaps)};
  p.params = {{"frames", "src", "num-buffers"}, {"pattern", "src", "pattern"}};
  return p;
}

inline Plan live(long udpPort = 0) {  // a live source that never delivers
  Plan p;
  p.elements = {el("u", "udpsrc", {{"port", std::to_string(udpPort)}}),
                el("k", "fakesink")};
  p.links = {ln("u", "src", "k", "sink")};
  return p;
}

// The step-1 run cases.
inline void runCases(engine::Engine& e, const std::string& tmp) {
  const std::string out = tmp + "/a.raw";

  // run_eos: the plan's own values are used
  auto r = run(e, recorder(out, "3"));
  CHECK_EQ(std::string(name(r.end)), std::string("eos"));
  CHECK_EQ(r.message, std::string(""));
  CHECK_EQ(fileSize(out), 3 * kFrame);

  // run_param: a run-time value wins; run_bad_value: refused with v2's text
  r = run(e, recorder(out, "1000000"), {{"frames", "5"}, {"pattern", "ball"}});
  CHECK(r.end == End::Eos && fileSize(out) == 5 * kFrame);
  r = run(e, recorder(out, "3"), {{"frames", "abc"}});
  CHECK(r.end == End::Error &&
        contains(r.message, "src.num-buffers: 'abc' is not valid, ") &&
        r.element == "src");
  r = run(e, recorder(out, "3"), {{"nope", "1"}});
  CHECK(r.end == End::Error && contains(r.message, "unknown parameter: nope"));

  // run_stop: a live run stopped ends as interrupted, quickly, with whole
  // frames in the file
  {
    auto observer = std::make_shared<Collect>();
    auto handle = e.run(recorder(out, "-1", true), {}, {}, observer);
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    const auto begin = std::chrono::steady_clock::now();
    handle.stop();
    r = handle.wait();
    const double took = std::chrono::duration<double, std::milli>(
                            std::chrono::steady_clock::now() - begin)
                            .count();
    CHECK_EQ(std::string(name(r.end)), std::string("interrupted"));
    CHECK(took < 2000);
    CHECK(fileSize(out) > 0 && fileSize(out) % kFrame == 0);
    CHECK(!observer->lines.empty());
  }

  // run_timeout
  r = run(e, recorder(out, "-1", true), {}, 700);
  CHECK_EQ(std::string(name(r.end)), std::string("timeout"));
  CHECK(r.ms >= 700 && r.ms < 4000);

  // stop_during_async: a live source that never delivers: no EOS is sent, the
  // run still ends at once
  {
    Plan p;
    p.elements = {el("u", "udpsrc", {{"port", "0"}}), el("k", "fakesink")};
    p.links = {ln("u", "src", "k", "sink")};
    r = run(e, p, {}, 300);
    CHECK_EQ(std::string(name(r.end)), std::string("timeout"));
    CHECK(r.ms < 1500);
  }

  // run_unknown_factory
  {
    Plan p;
    p.elements = {el("x", "no_such_factory_xyz")};
    r = run(e, p);
    CHECK(r.end == End::Error && r.element == "x" &&
          contains(r.message, "was not found"));
  }

  // run_free_src, run_link_refused
  {
    Plan p;
    p.elements = {el("v", "videotestsrc", {{"num-buffers", "3"}}),
                  el("c", "videoconvert")};
    p.links = {ln("v", "src", "c", "sink")};
    r = run(e, p);
    CHECK(r.end == End::Refused && contains(r.message, "c.src"));
    p.elements = {el("a", "audiotestsrc", {{"num-buffers", "3"}}),
                  el("k", "fakesink")};
    p.links = {ln("a", "src", "k", "sink", "video/x-raw")};
    r = run(e, p);
    CHECK(r.end == End::Refused &&
          contains(r.message, "a.src -> k.sink was refused"));
  }

  // run_request_pads, run_sinkpad_props
  {
    Plan p;
    p.elements = {el("v", "videotestsrc", {{"num-buffers", "3"}}),
                  el("t", "tee", {}, {{"src_%u", 2}}),
                  el("q1", "queue"),
                  el("q2", "queue"),
                  el("mix", "compositor"),
                  el("k", "fakesink")};
    p.links = {ln("v", "src", "t", "sink"),
               ln("t", "src_%u#0", "q1", "sink"),
               ln("t", "src_%u#1", "q2", "sink"),
               ln("q1", "src", "mix", "sink_%u", "", {{"xpos", "20"}}),
               ln("q2", "src", "mix", "sink_%u"),
               ln("mix", "src", "k", "sink")};
    r = run(e, p);
    CHECK_EQ(std::string(name(r.end)), std::string("eos"));
    p.links[3].sinkPadProps = {{"xpos", "wide"}};
    r = run(e, p);
    CHECK(r.end == End::Error &&
          contains(r.message, "mix.sink_%u::xpos: 'wide' is not valid"));
  }

  // run_sometimes_pad, run_missing_sometimes
  {
    const std::string wav = tmp + "/a.wav";
    Plan w;
    w.elements = {el("a", "audiotestsrc", {{"num-buffers", "5"}}),
                  el("e", "wavenc"), el("f", "filesink", {{"location", wav}})};
    w.links = {ln("a", "src", "e", "sink"), ln("e", "src", "f", "sink")};
    CHECK(run(e, w).end == End::Eos);

    Plan p;
    p.elements = {el("f", "filesrc", {{"location", wav}}),
                  el("dm", "decodebin"), el("k", "fakesink")};
    p.links = {ln("f", "src", "dm", "sink"), ln("dm", "src_%u#0", "k", "sink")};
    r = run(e, p);
    CHECK_EQ(std::string(name(r.end)), std::string("eos"));
    p.elements.push_back(el("k2", "fakesink"));
    p.links.push_back(ln("dm", "src_%u#1", "k2", "sink"));
    r = run(e, p, {}, 5000);
    CHECK(r.end == End::Error && contains(r.message, "dm.src_%u#1") &&
          r.element == "dm");
    if (!contains(r.message, "dm.src_%u#1"))
      std::printf("   missing: %s %s\n", name(r.end), r.message.c_str());
    std::remove(wav.c_str());
  }

  // run_error_attribution
  {
    Plan p;
    p.elements = {el("file", "filesrc", {{"location", "/nonexistent/x.avi"}}),
                  el("k", "fakesink")};
    p.links = {ln("file", "src", "k", "sink")};
    r = run(e, p);
    CHECK(r.end == End::Error && r.message.rfind("file: ", 0) == 0 &&
          r.element == "file");
  }

  std::remove(out.c_str());
}

// Step 2: the registry's questions and validation.
inline void catalogCases(engine::Engine& e) {
  std::puts("-- catalog");
  const auto all = e.factories();
  bool fakesink = false;
  for (const auto& f : all) fakesink |= f.factory == "fakesink" && f.isSink;
  CHECK(fakesink);
  CHECK(e.version().plugins.elements == static_cast<int>(all.size()));
  auto info = e.factory("tee");
  CHECK(std::holds_alternative<model::FactoryInfo>(info) &&
        !std::get<model::FactoryInfo>(info).padTemplates.empty());
  auto none = e.factory("no_such_factory_xyz");
  CHECK(std::holds_alternative<std::string>(none) &&
        contains(std::get<std::string>(none), "was not found"));
  auto sinks = e.compatible("audio/x-raw");
  CHECK(std::holds_alternative<std::vector<std::string>>(sinks) &&
        !std::get<std::vector<std::string>>(sinks).empty());
  auto caps = e.caps("video/x-raw,width=3");
  CHECK(std::holds_alternative<model::ParsedCaps>(caps) &&
        std::get<model::ParsedCaps>(caps).text == "video/x-raw, width=(int)3");
  CHECK(std::holds_alternative<std::string>(e.caps("%%%")));
}

inline void validateCases(engine::Engine& e) {
  using Status = engine::Report::Status;
  std::puts("-- validate");
  Plan open;  // a free src pad gets a temporary end and its caps
  open.elements = {el("v", "videotestsrc", {{"num-buffers", "3"}})};
  std::vector<std::string> said;
  engine::CancelToken never;
  auto r = e.validate(
      open, {0, [&](const std::string& l) { said.push_back(l); }}, never);
  CHECK(r.status == Status::Ok && r.pads.size() == 1 &&
        r.pads[0].temporaryEnd && contains(r.pads[0].caps, "video/x-raw"));
  CHECK(!r.complete && !said.empty());
  Plan bad;
  bad.elements = {el("x", "no_such_factory_xyz")};
  r = e.validate(bad, {}, never);
  CHECK(r.status == Status::Error && r.errorElement == "x");

  r = e.validate(
      live(), {300, {}},
      never);  // a live source that never delivers: the timeout ends it
  CHECK(r.status == Status::Timeout && r.ms < 1500);

  engine::CancelToken cancel;
  std::thread asker([&] {
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    cancel.cancel();
  });
  const auto begin = std::chrono::steady_clock::now();
  r = e.validate(live(), {5000, {}}, cancel);
  const double took = std::chrono::duration<double, std::milli>(
                          std::chrono::steady_clock::now() - begin)
                          .count();
  asker.join();
  CHECK(r.status == Status::Error && contains(r.message, "asked to stop"));
  CHECK(took < 800);  // cancelled after 300 ms; within 500 ms of that
  if (!(took < 800)) std::printf("   cancel took %.0f ms\n", took);
}

// Step 3: samples of a run that is measured.
inline void metricsCases(engine::Engine& e) {
  std::puts("-- samples");
  auto measured = [&](const Plan& plan, long timeoutMs, bool measure,
                      Collect& seen) {
    auto handle = e.run(plan, {}, {timeoutMs, measure},
                        std::shared_ptr<Collect>(&seen, [](Collect*) {}));
    return handle.wait();
  };
  Plan ten;
  ten.elements = {el("v", "videotestsrc", {{"num-buffers", "10"}}),
                  el("i", "identity"), el("k", "fakesink")};
  ten.links = {ln("v", "src", "i", "sink"), ln("i", "src", "k", "sink")};
  {
    Collect seen;
    CHECK(measured(ten, 0, true, seen).end == End::Eos);
    CHECK(!seen.samples.empty() && seen.done && !seen.late);
    std::uint64_t out = 0, passed = 0;
    for (const auto& s : seen.samples) {
      CHECK(s.elements.size() == 3 && s.elements[0].element == "v" &&
            s.elements[2].element == "k");
      out += s.elements[0].outputBuffers;
      passed += s.elements[1].inputBuffers;
    }
    CHECK(out == 10 && passed == 10);
    CHECK(!seen.samples.empty() && seen.samples.back().elements[0].queueMs <
                                       0);  // unknown stays unknown
  }
  {
    Collect seen;
    CHECK(measured(ten, 0, false, seen).end == End::Eos);
    CHECK(seen.samples.empty());
  }
  {  // a live run: a sample every 250 ms and one at the end
    Plan p = ten;
    p.elements[0].props = {{"is-live", "true"}};
    Collect seen;
    CHECK(measured(p, 900, true, seen).end == End::Timeout);
    CHECK(seen.samples.size() >= 3);
    bool age = false;
    for (const auto& s : seen.samples) age = age || s.elements[0].ageMs >= 0;
    CHECK(age);
    for (size_t i = 1; i < seen.samples.size(); ++i)
      CHECK(seen.samples[i].elapsedMs > seen.samples[i - 1].elapsedMs);
  }
  {  // refused while it runs: what was measured until then is still told
    Plan p;
    p.elements = {el("a", "audiotestsrc", {{"num-buffers", "5"}}),
                  el("w", "wavenc"), el("d", "decodebin")};
    p.links = {ln("a", "src", "w", "sink"), ln("w", "src", "d", "sink")};
    Collect seen;
    CHECK(measured(p, 5000, true, seen).end == End::Refused);
    CHECK(!seen.samples.empty() && !seen.late);
  }
}

// Step 3: a description imported; the plan it gives is one the same engine
// accepts.
inline void importCases(engine::Engine& e) {
  std::puts("-- import");
  auto imported = [&](const std::string& text, long probeMs) {
    auto r = e.import(text, probeMs);
    if (auto* why = std::get_if<std::string>(&r))
      std::printf("   %s -> %s\n", text.c_str(), why->c_str());
    CHECK(std::holds_alternative<model::Imported>(r));
    return std::holds_alternative<model::Imported>(r)
               ? std::get<model::Imported>(r)
               : model::Imported{};
  };
  auto why = [&](const std::string& text, long probeMs) {
    auto r = e.import(text, probeMs);
    return std::holds_alternative<std::string>(r) ? std::get<std::string>(r)
                                                  : "";
  };
  for (const char* text :
       {"videotestsrc is-live=true ! queue name=cam.0 ! fakesink sync=false",
        "videotestsrc is-live=true ! tee name=t t. ! queue ! fakesink "
        "sync=false t. ! queue ! fakesink sync=false",
        "videotestsrc num-buffers=30 ! jpegenc ! decodebin ! fakesink "
        "sync=false",
        "audiotestsrc num-buffers=5 ! audioconvert ! alawenc ! flvmux name=mux "
        "! fakesink sync=false"}) {
    const auto r = e.validate(imported(text, 2000).plan, {5000, {}},
                              engine::CancelToken{});
    if (!r.complete) std::printf("   %s: %s\n", text, r.message.c_str());
    CHECK(r.status == engine::Report::Status::Ok && r.complete);
  }
  std::string mixer = "compositor name=mix ! fakesink sync=false";
  for (int i = 0; i < 6; ++i)
    mixer += " videotestsrc num-buffers=3 pattern=" + std::to_string(i) +
             " ! mix.sink_" + std::to_string(i);
  const auto mixed = imported(mixer, 0);
  CHECK(mixed.plan.elements.size() == 8 && mixed.plan.links.size() == 7 &&
        mixed.next == 8 && mixed.requestSink.size() == 1);
  for (size_t i = 0; i < 6 && i < mixed.plan.links.size(); ++i)
    CHECK(mixed.plan.links[i].src.element ==
              "videotestsrc_" + std::to_string(i) &&
          mixed.plan.links[i].sink.name == "sink_%u");
  CHECK(run(e, mixed.plan, {}, 10000).end == End::Eos);
  CHECK(contains(why("no_such_element_xyz ! fakesink", 0),
                 "no_such_element_xyz"));
  CHECK(contains(why("queue name=q ! identity ! q.", 0), "cycle"));
  for (long bad : {-1L, 10001L})
    CHECK(contains(why("videotestsrc ! fakesink", bad), "probe time must be"));
}

// Step 4: a plugin dropped in a searched folder is known after refresh().
inline void refreshCases(engine::Engine& e, const std::string& tmp) {
  std::puts("-- refresh");
  Plan p;
  p.elements = {el("v", "videotestsrc", {{"num-buffers", "3"}}),
                el("x", "gpstestsound"), el("k", "fakesink")};
  p.links = {ln("v", "src", "x", "sink"), ln("x", "src", "k", "sink")};
  CHECK(!lists(e, "gpstestsound"));
  CHECK(e.validate(p, {}, engine::CancelToken{}).errorElement == "x");
  drop(testPlugin("sound"), tmp + "/plugins");
  e.refresh();
  CHECK(lists(e, "gpstestsound"));
  CHECK(std::holds_alternative<model::FactoryInfo>(e.factory("gpstestsound")));
  CHECK(e.validate(p, {}, engine::CancelToken{}).status ==
        engine::Report::Status::Ok);
  CHECK(run(e, p).end == End::Eos);
}

// Everything; the caller finishes with gps::testing::finish.
inline void engineContract(engine::Engine& e, const std::string& tmp) {
  runCases(e, tmp);
  catalogCases(e);
  validateCases(e);
  metricsCases(e);
  importCases(e);
  refreshCases(e, tmp);
}

}  // namespace gps::contract

#endif  // GPS_V3_ENGINE_API_TESTS_CONTRACT_H_
