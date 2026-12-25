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
using gps::testing::Contains;
using model::Plan;

namespace {

const char* const kCaps = "application/x-test, n=(int)1";

Plan::Element El(const std::string& name, const std::string& factory,
                 std::map<std::string, std::string> props = {}) {
  return {name, factory, std::move(props), {}};
}

Plan::Link Ln(const std::string& src, const std::string& sink) {
  return {{src, "src", -1}, {sink, "sink"}, "", {}};
}

void Wait(int ms) {
  std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

std::unique_ptr<gst::LivePipeline> Make(const Plan& plan,
                                        const gst::Options& options) {
  auto r = gst::LivePipeline::Create(plan, options);
  if (r.error) std::printf("   create: %s\n", r.error->message.c_str());
  GPS_CHECK(r.pipeline);
  return std::move(r.pipeline);
}

// Asks for the end until the pipeline took it, then waits for it: "eos",
// "error: ..." or "timeout".
std::string Finish(gst::LivePipeline& p) {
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
  gst::FrameFn Fn() {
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

std::optional<std::string> Give(gst::LivePipeline& p, const std::string& text,
                                std::uint64_t pts,
                                const std::string& caps = "") {
  gst::Frame f;
  f.data = reinterpret_cast<const std::uint8_t*>(text.data());
  f.size = text.size();
  f.pts_ns = pts;
  f.caps = caps;
  return p.Push("in", f);
}

}  // namespace

int main(int argc, char** argv) {
  gst_init(&argc, &argv);

  Plan filter;
  filter.elements = {El("id", "identity")};
  gst::Options open;
  open.host_ports = {{"in", "id", "sink", false, "ANY"},
                     {"out", "id", "src", true, "ANY"}};

  // Twenty frames in, the same twenty out: bytes, times, caps; a format that
  // changes on the way.
  {
    Taken taken;
    auto p = Make(filter, open);
    GPS_CHECK(p->snapshot().free_src_pads.empty());
    p->OnFrame("out", taken.Fn());
    GPS_CHECK(p->Play());
    for (int i = 0; i < 20; ++i) {
      GPS_CHECK(!Give(*p, "frame" + std::to_string(i), i * 1000,
                      i == 0    ? kCaps
                      : i == 10 ? "application/x-test, n=(int)2"
                                : ""));
    }
    GPS_CHECK_EQ(
        Finish(*p),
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
    GPS_CHECK(Contains(names, "gps_appsrc_in ") &&
              Contains(names, "gps_fakesink_out "));
  }

  // Given faster than they are read: some wait, then it says so.
  {
    auto p = Make(filter, open);  // not playing: nobody reads
    const std::string big(std::size_t{100} * 1024 * 1024, 'x');
    GPS_CHECK(!Give(*p, big, 0, kCaps) && !Give(*p, big, 1));
    GPS_CHECK(Contains(Give(*p, big, 2).value_or(""),
                       "does not keep up: 200 MB of frames wait"));
  }

  // What cannot be given, and why.
  {
    auto p = Make(filter, open);
    GPS_CHECK(p->Play());
    GPS_CHECK_EQ(Give(*p, "x", 0, "video/x-raw, width=[1, 9]").value_or(""),
                 std::string("the frame's caps are not one exact format: "
                             "video/x-raw, width=[1, 9]"));
    GPS_CHECK_EQ(
        Give(*p, "x", 0, "not caps!").value_or(""),
        std::string("the frame's caps are not one exact format: not caps!"));
    gst::Frame none;
    none.size = 4;
    GPS_CHECK_EQ(p->Push("in", none).value_or(""),
                 std::string("the frame has no data"));
    GPS_CHECK_EQ(p->Push("nope", {}).value_or(""),
                 std::string("unknown sink port: nope"));
    GPS_CHECK_EQ(p->Push("out", {}).value_or(""),
                 std::string("unknown sink port: out"));
    GPS_CHECK(!Give(*p, "x", 0, kCaps));
    p->OnFrame("nope", [](const gst::Frame&) {});  // nobody: no harm
    p->Stop();
    GPS_CHECK(Contains(Give(*p, "x", 0).value_or(""), "push-buffer failed"));
  }

  // A port whose format is known needs none with the frames; an end without any
  // frame is an end too.
  {
    gst::Options known = open;
    known.host_ports[0].caps = kCaps;
    Taken taken;
    auto p = Make(filter, known);
    p->OnFrame("out", taken.Fn());
    GPS_CHECK(p->Play());
    GPS_CHECK(!Give(*p, "x", 0));
    GPS_CHECK_EQ(Finish(*p), std::string("eos"));
    GPS_CHECK_EQ(taken.count() == 1 ? taken.caps[0] : "none",
                 std::string(kCaps));

    auto empty = Make(filter, open);
    GPS_CHECK(empty->Play());
    GPS_CHECK_EQ(Finish(*empty), std::string("eos"));
  }

  // The host's frames beside a source of the pipeline's own: one end for both.
  {
    Plan both = filter;
    both.elements.push_back(El("v", "videotestsrc", {{"is-live", "true"}}));
    both.elements.push_back(El("k", "fakesink"));
    both.links = {Ln("v", "k")};
    auto p = Make(both, open);
    GPS_CHECK(p->Play());
    GPS_CHECK(!Give(*p, "x", 0, kCaps));
    GPS_CHECK_EQ(Finish(*p), std::string("eos"));
  }

  // Pause and go on; a parameter written and read while it plays; what is
  // measured.
  {
    Plan live;
    live.elements = {El("v", "videotestsrc", {{"is-live", "true"}})};
    live.params = {{"look", "v", "pattern"}, {"name", "v", "nope"}};
    gst::Options o;
    o.meter = true;
    o.host_ports = {{"out", "v", "src", true, ""}};
    Taken taken;
    auto p = Make(live, o);
    p->OnFrame("out", taken.Fn());
    GPS_CHECK(p->Play());
    for (int i = 0; i < 100 && taken.count() < 3; ++i) Wait(20);
    GPS_CHECK(taken.count() >= 3);
    GPS_CHECK(p->Pause());
    Wait(150);
    const size_t paused = taken.count();
    Wait(200);
    GPS_CHECK_EQ(taken.count(), paused);
    GPS_CHECK(p->Play());
    for (int i = 0; i < 100 && taken.count() <= paused; ++i) Wait(20);
    GPS_CHECK(taken.count() > paused);

    GPS_CHECK_EQ(p->param("look").value_or("?"), std::string("smpte"));
    GPS_CHECK(!p->SetParam("look", "snow"));
    GPS_CHECK_EQ(p->param("look").value_or("?"), std::string("snow"));
    GPS_CHECK(Contains(p->SetParam("look", "nothing").value_or(""),
                       "v.pattern: 'nothing' is not valid"));
    GPS_CHECK_EQ(p->param("look").value_or("?"), std::string("snow"));
    GPS_CHECK_EQ(
        p->SetParam("nope", "1").value_or(""),
        std::string("unknown parameter: nope. This pipeline has these: "
                    "look, name"));
    GPS_CHECK(!p->param("nope"));
    GPS_CHECK(!p->param("name"));  // its element has no such property

    const auto readings = p->ReadMeter();
    GPS_CHECK_EQ(readings.size(),
                 size_t(1));  // the ports' ends are not the plan's
    if (!readings.empty()) GPS_CHECK_EQ(readings[0].element, std::string("v"));

    p->OnFrame("out", {});  // nobody any more
    Wait(100);
    const size_t quiet = taken.count();
    Wait(150);
    GPS_CHECK_EQ(taken.count(), quiet);
  }

  // Two threads give to one port; the pipeline ends while a frame is being
  // taken.
  {
    std::atomic<bool> inside{false};
    std::atomic<int> calls{0};
    auto p = Make(filter, open);
    p->OnFrame("out", [&](const gst::Frame&) {
      inside = true;
      ++calls;
      Wait(60);
      inside = false;
    });
    GPS_CHECK(p->Play());
    std::thread a([&] {
      for (int i = 0; i < 200; ++i) Give(*p, "x", 0, kCaps);
    });
    std::thread b([&] {
      for (int i = 0; i < 200; ++i) Give(*p, "x", 0, kCaps);
    });
    for (int i = 0; i < 100 && !inside; ++i) Wait(10);
    GPS_CHECK(inside);
    p->Stop();
    GPS_CHECK(!inside);
    const int before = calls;
    a.join();
    b.join();
    Wait(100);
    GPS_CHECK_EQ(calls.load(), before);
  }

  // A host that stops while frames wait does not wait for them, though it asked
  // for the end.
  {
    Plan slow = filter;
    slow.elements = {El("id", "identity", {{"sleep-time", "20000"}})};
    for (int i = 0; i < 5; ++i) {
      auto p = Make(slow, open);
      GPS_CHECK(p->Play());
      for (int n = 0; n < 60; ++n) GPS_CHECK(!Give(*p, "x", 0, kCaps));
      for (int n = 0; n < 100 && !p->SendEos(); ++n) Wait(1);
      const auto began = std::chrono::steady_clock::now();
      p->Stop();
      GPS_CHECK(std::chrono::steady_clock::now() - began <
                std::chrono::milliseconds(300));
    }
  }

  return gps::testing::Finish("frames_test");
}
