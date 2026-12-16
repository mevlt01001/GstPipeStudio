// frames_test.cc – a host program's frames, pause and parameters on a live
// pipeline.
// SPDX-License-Identifier: MIT
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <gst/gst.h>

#include "gst/pipeline/pipeline.h"
#include "model/plan/plan.h"
#include "testing/check.h"

namespace gst = gps::gst;
namespace model = gps::model;
using gps::testing::contains;
using model::Plan;

namespace {

const char* const kCaps = "application/x-test, n=(int)1";

Plan::Element el(const std::string& name, const std::string& factory,
                 std::map<std::string, std::string> props = {}) {
  return {name, factory, std::move(props), {}};
}

Plan::Link ln(const std::string& src, const std::string& sink) {
  return {{src, "src", -1}, {sink, "sink"}, "", {}};
}

void wait(int ms) {
  std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

std::unique_ptr<gst::LivePipeline> make(const Plan& plan,
                                        const gst::Options& options) {
  auto r = gst::LivePipeline::create(plan, options);
  if (r.error) std::printf("   create: %s\n", r.error->message.c_str());
  GPS_CHECK(r.pipeline);
  return std::move(r.pipeline);
}

// Asks for the end until the pipeline took it, then waits for it: "eos",
// "error: ..." or "timeout".
std::string finish(gst::LivePipeline& p) {
  bool sent = false;
  for (int i = 0; i < 100; ++i) {
    if (!sent) sent = p.SendEos();
    if (auto e = p.PollBus(50)) {
      if (e->kind == gst::BusEvent::Kind::kEos) return "eos";
      if (e->kind == gst::BusEvent::Kind::kError) return "error: " + e->message;
    }
  }
  return "timeout";
}

struct Taken {
  std::mutex mutex;
  std::vector<std::string> data, caps;
  std::vector<std::uint64_t> pts;
  gst::FrameFn fn() {
    return [this](const gst::Frame& f) {
      std::lock_guard<std::mutex> lock(mutex);
      data.emplace_back(reinterpret_cast<const char*>(f.data), f.size);
      caps.push_back(f.caps);
      pts.push_back(f.pts_ns);
    };
  }
  size_t count() {
    std::lock_guard<std::mutex> lock(mutex);
    return data.size();
  }
};

std::optional<std::string> give(gst::LivePipeline& p, const std::string& text,
                                std::uint64_t pts,
                                const std::string& caps = "") {
  gst::Frame f;
  f.data = reinterpret_cast<const std::uint8_t*>(text.data());
  f.size = text.size();
  f.pts_ns = pts;
  f.caps = caps;
  return p.push("in", f);
}

}  // namespace

int main(int argc, char** argv) {
  gst_init(&argc, &argv);

  Plan filter;
  filter.elements = {el("id", "identity")};
  gst::Options open;
  open.host_ports = {{"in", "id", "sink", false, "ANY"},
                     {"out", "id", "src", true, "ANY"}};

  // Twenty frames in, the same twenty out: bytes, times, caps; a format that
  // changes on the way.
  {
    Taken taken;
    auto p = make(filter, open);
    GPS_CHECK(p->snapshot().free_src_pads.empty());
    p->OnFrame("out", taken.fn());
    GPS_CHECK(p->play());
    for (int i = 0; i < 20; ++i) {
      GPS_CHECK(!give(*p, "frame" + std::to_string(i), i * 1000,
                      i == 0    ? kCaps
                      : i == 10 ? "application/x-test, n=(int)2"
                                : ""));
    }
    GPS_CHECK_EQ(
        finish(*p),
        std::string("eos"));  // asked for at once: nothing given is lost
    GPS_CHECK_EQ(taken.count(), size_t(20));
    for (size_t i = 0; i < taken.count(); ++i) {
      GPS_CHECK_EQ(taken.data[i], "frame" + std::to_string(i));
      GPS_CHECK_EQ(taken.pts[i], std::uint64_t(i * 1000));
      GPS_CHECK_EQ(
          taken.caps[i],
          std::string(i < 10 ? kCaps : "application/x-test, n=(int)2"));
    }
    // the names a host may look for
    std::string names;
    for (const auto& s : p->pads()) names += s.element + " ";
    GPS_CHECK(contains(names, "gps_appsrc_in ") &&
              contains(names, "gps_fakesink_out "));
  }

  // What cannot be given, and why.
  {
    auto p = make(filter, open);
    GPS_CHECK(p->play());
    GPS_CHECK_EQ(give(*p, "x", 0, "video/x-raw, width=[1, 9]").value_or(""),
                 std::string("the frame's caps are not one exact format: "
                             "video/x-raw, width=[1, 9]"));
    GPS_CHECK_EQ(
        give(*p, "x", 0, "not caps!").value_or(""),
        std::string("the frame's caps are not one exact format: not caps!"));
    gst::Frame none;
    none.size = 4;
    GPS_CHECK_EQ(p->push("in", none).value_or(""),
                 std::string("the frame has no data"));
    GPS_CHECK_EQ(p->push("nope", {}).value_or(""),
                 std::string("unknown sink port: nope"));
    GPS_CHECK_EQ(p->push("out", {}).value_or(""),
                 std::string("unknown sink port: out"));
    GPS_CHECK(!give(*p, "x", 0, kCaps));
    p->OnFrame("nope", [](const gst::Frame&) {});  // nobody: no harm
    p->stop();
    GPS_CHECK(contains(give(*p, "x", 0).value_or(""), "push-buffer failed"));
  }

  // A port whose format is known needs none with the frames; an end without any
  // frame is an end too.
  {
    gst::Options known = open;
    known.host_ports[0].caps = kCaps;
    Taken taken;
    auto p = make(filter, known);
    p->OnFrame("out", taken.fn());
    GPS_CHECK(p->play());
    GPS_CHECK(!give(*p, "x", 0));
    GPS_CHECK_EQ(finish(*p), std::string("eos"));
    GPS_CHECK_EQ(taken.count() == 1 ? taken.caps[0] : "none",
                 std::string(kCaps));

    auto empty = make(filter, open);
    GPS_CHECK(empty->play());
    GPS_CHECK_EQ(finish(*empty), std::string("eos"));
  }

  // The host's frames beside a source of the pipeline's own: one end for both
  // (v2 never ended).
  {
    Plan both = filter;
    both.elements.push_back(el("v", "videotestsrc", {{"is-live", "true"}}));
    both.elements.push_back(el("k", "fakesink"));
    both.links = {ln("v", "k")};
    auto p = make(both, open);
    GPS_CHECK(p->play());
    GPS_CHECK(!give(*p, "x", 0, kCaps));
    GPS_CHECK_EQ(finish(*p), std::string("eos"));
  }

  // Pause and go on; a parameter written and read while it plays; what is
  // measured.
  {
    Plan live;
    live.elements = {el("v", "videotestsrc", {{"is-live", "true"}})};
    live.params = {{"look", "v", "pattern"}, {"name", "v", "nope"}};
    gst::Options o;
    o.meter = true;
    o.host_ports = {{"out", "v", "src", true, ""}};
    Taken taken;
    auto p = make(live, o);
    p->OnFrame("out", taken.fn());
    GPS_CHECK(p->play());
    for (int i = 0; i < 100 && taken.count() < 3; ++i) wait(20);
    GPS_CHECK(taken.count() >= 3);
    GPS_CHECK(p->pause());
    wait(150);
    const size_t paused = taken.count();
    wait(200);
    GPS_CHECK_EQ(taken.count(), paused);
    GPS_CHECK(p->play());
    for (int i = 0; i < 100 && taken.count() <= paused; ++i) wait(20);
    GPS_CHECK(taken.count() > paused);

    GPS_CHECK_EQ(p->param("look").value_or("?"), std::string("smpte"));
    GPS_CHECK(!p->SetParam("look", "snow"));
    GPS_CHECK_EQ(p->param("look").value_or("?"), std::string("snow"));
    GPS_CHECK(contains(p->SetParam("look", "nothing").value_or(""),
                       "v.pattern: 'nothing' is not valid"));
    GPS_CHECK_EQ(p->param("look").value_or("?"), std::string("snow"));
    GPS_CHECK_EQ(p->SetParam("nope", "1").value_or(""),
                 std::string("unknown parameter: nope"));
    GPS_CHECK(!p->param("nope"));
    GPS_CHECK(!p->param("name"));  // its element has no such property

    const auto readings = p->ReadMeter();
    GPS_CHECK_EQ(readings.size(),
                 size_t(1));  // the ports' ends are not the plan's
    if (!readings.empty()) GPS_CHECK_EQ(readings[0].element, std::string("v"));

    p->OnFrame("out", {});  // nobody any more
    wait(100);
    const size_t quiet = taken.count();
    wait(150);
    GPS_CHECK_EQ(taken.count(), quiet);
  }

  // Two threads give to one port; the pipeline ends while a frame is being
  // taken.
  {
    std::atomic<bool> inside{false};
    std::atomic<int> calls{0};
    auto p = make(filter, open);
    p->OnFrame("out", [&](const gst::Frame&) {
      inside = true;
      ++calls;
      wait(60);
      inside = false;
    });
    GPS_CHECK(p->play());
    std::thread a([&] {
      for (int i = 0; i < 200; ++i) give(*p, "x", 0, kCaps);
    });
    std::thread b([&] {
      for (int i = 0; i < 200; ++i) give(*p, "x", 0, kCaps);
    });
    for (int i = 0; i < 100 && !inside; ++i) wait(10);
    GPS_CHECK(inside);
    p->stop();
    GPS_CHECK(!inside);
    const int before = calls;
    a.join();
    b.join();
    wait(100);
    GPS_CHECK_EQ(calls.load(), before);
  }

  return gps::testing::finish("frames_test");
}
