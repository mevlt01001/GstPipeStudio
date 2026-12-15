// meter_test.cc – what readMeter() counts (v2
// gstreamer/tests/telemetry_test.cpp, and real QoS messages).
// SPDX-License-Identifier: MIT
#include <chrono>
#include <cstdio>

#include <gst/gst.h>

#include "gst/pipeline/pipeline.h"
#include "testing/check.h"

using namespace gps;
using model::MeterReading;
using model::Plan;

namespace {

// a chain of elements, each one's src linked to the next one's sink
Plan chain(const std::vector<Plan::Element>& elements) {
  Plan p;
  p.elements = elements;
  for (size_t i = 1; i < elements.size(); ++i)
    p.links.push_back({{elements[i - 1].name, "src", -1},
                       {elements[i].name, "sink"},
                       "",
                       {}});
  return p;
}

std::unique_ptr<gst::LivePipeline> make(const Plan& plan, bool meter = true) {
  gst::Options o;
  o.meter = meter;
  auto made = gst::LivePipeline::create(plan, o);
  CHECK(made.pipeline != nullptr);
  return std::move(made.pipeline);
}

// Plays until EOS, or until enough() of a reading; the readings add up in `sum`
// (the two "now" values are the last).
template <class Enough>
bool play(gst::LivePipeline& p, std::vector<MeterReading>& sum, int ms,
          Enough enough) {
  p.play();
  const auto end =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
  for (bool eos = false; std::chrono::steady_clock::now() < end;) {
    if (auto e = p.pollBus(20)) eos = e->kind == gst::BusEvent::Kind::Eos;
    const auto now = p.readMeter();
    if (sum.empty()) sum.resize(now.size());
    for (size_t i = 0; i < now.size(); ++i) {
      MeterReading& s = sum[i];
      const MeterReading& n = now[i];
      s.element = n.element;
      s.in += n.in, s.out += n.out, s.cycles += n.cycles,
          s.ageCount += n.ageCount;
      s.qosProcessed += n.qosProcessed, s.qosDropped += n.qosDropped;
      s.pendingMs = n.pendingMs, s.queueMs = n.queueMs;
    }
    if (eos || enough(sum)) return true;
  }
  return false;
}
bool never(const std::vector<MeterReading>&) { return false; }

}  // namespace

int main(int argc, char** argv) {
  gst_init(&argc, &argv);

  std::puts("-- buffers in and out, cycles; plan order");
  {
    auto p = make(chain({{"v", "videotestsrc", {{"num-buffers", "10"}}, {}},
                         {"i", "identity", {}, {}},
                         {"k", "fakesink", {}, {}}}));
    std::vector<MeterReading> sum;
    CHECK(play(*p, sum, 5000, never));
    CHECK_EQ(sum.size(), 3u);
    CHECK(sum[0].element == "v" && sum[0].in == 0 && sum[0].out == 10);
    CHECK(sum[1].element == "i" && sum[1].in == 10 && sum[1].out == 10 &&
          sum[1].cycles == 10);
    CHECK(sum[2].element == "k" && sum[2].in == 10 && sum[2].out == 0);
    CHECK(sum[1].queueMs < 0 && sum[1].ageCount == 0);
    CHECK(sum[2].pendingMs <
          0);  // no src pad: nothing it takes in waits for an output
  }

  std::puts("-- a queue's level; a live source's buffers have an age");
  {
    auto p = make(chain({{"v", "videotestsrc", {{"is-live", "true"}}, {}},
                         {"q", "queue", {}, {}},
                         {"k", "fakesink", {}, {}}}));
    std::vector<MeterReading> sum;
    CHECK(play(*p, sum, 3000, [](const auto& s) { return s[0].ageCount > 0; }));
    CHECK(sum[1].queueMs >= 0 && sum[0].queueMs < 0);
  }

  std::puts("-- pads that come while it plays, src and sink");
  {
    Plan p = chain({{"v", "videotestsrc", {{"num-buffers", "10"}}, {}},
                    {"e", "jpegenc", {}, {}},
                    {"d", "decodebin", {}, {}}});
    p.elements.push_back({"mix", "compositor", {}, {}});
    p.elements.push_back({"k", "fakesink", {}, {}});
    p.links.push_back({{"d", "src_%u", 0}, {"mix", "sink_%u"}, "", {}});
    p.links.push_back({{"mix", "src", -1}, {"k", "sink"}, "", {}});
    auto live = make(p);
    std::vector<MeterReading> sum;
    CHECK(play(*live, sum, 5000, never));
    CHECK(sum[2].out == 10 && sum[3].in == 10);
  }

  std::puts(
      "-- a sink that drops late buffers tells so "
      "(examples/monitoring/03-qos-drops.conf)");
  {
    auto p = make(chain(
        {{"v", "videotestsrc", {{"is-live", "true"}}, {}},
         {"q", "queue", {{"max-size-buffers", "5"}}, {}},
         {"i", "identity", {{"sleep-time", "80000"}}, {}},
         {"k",
          "fakesink",
          {{"sync", "true"}, {"qos", "true"}, {"max-lateness", "1000000"}},
          {}}}));
    std::vector<MeterReading> sum;
    CHECK(
        play(*p, sum, 5000, [](const auto& s) { return s[3].qosDropped > 0; }));
  }

  std::puts("-- not asked for: nothing is counted");
  {
    auto p = make(chain({{"v", "videotestsrc", {{"num-buffers", "3"}}, {}},
                         {"k", "fakesink", {}, {}}}),
                  false);
    std::vector<MeterReading> sum;
    CHECK(play(*p, sum, 5000, never));
    CHECK(sum.empty());
  }
  return gps::testing::finish("meter_test");
}
