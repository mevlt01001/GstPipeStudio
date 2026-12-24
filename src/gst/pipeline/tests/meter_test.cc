// meter_test.cc – what ReadMeter() counts, real QoS messages included.
// SPDX-License-Identifier: MIT
#include "model/meter/meter.h"

#include <chrono>
#include <cstdio>
#include <memory>
#include <utility>
#include <vector>

#include <gst/base/gstbasesink.h>
#include <gst/gst.h>

#include "gst/pipeline/bin_host.h"
#include "gst/pipeline/pipeline.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "testing/check.h"

namespace gst = gps::gst;
namespace model = gps::model;
using model::MeterReading;
using model::Plan;

namespace {

// a chain of elements, each one's src linked to the next one's sink
Plan Chain(const std::vector<Plan::Element>& elements) {
  Plan p;
  p.elements = elements;
  for (size_t i = 1; i < elements.size(); ++i) {
    p.links.push_back({{elements[i - 1].name, "src", -1},
                       {elements[i].name, "sink"},
                       "",
                       {}});
  }
  return p;
}

std::unique_ptr<gst::LivePipeline> Make(const Plan& plan, bool meter = true) {
  gst::Options o;
  o.meter = meter;
  auto made = gst::LivePipeline::Create(plan, o);
  GPS_CHECK(made.pipeline != nullptr);
  return std::move(made.pipeline);
}

// Plays until EOS, or until enough() of a reading; the readings add up in `sum`
// (the two "now" values are the last).
template <class Enough>
bool Play(gst::LivePipeline& p, std::vector<MeterReading>& sum, int ms,
          Enough enough) {
  p.Play();
  const auto end =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
  for (bool eos = false; std::chrono::steady_clock::now() < end;) {
    if (auto e = p.PollBus(20)) eos = e->kind == gst::BusEvent::Kind::kEos;
    const auto now = p.ReadMeter();
    if (sum.empty()) sum.resize(now.size());
    for (size_t i = 0; i < now.size(); ++i) {
      MeterReading& s = sum[i];
      const MeterReading& n = now[i];
      s.element = n.element;
      s.in += n.in, s.out += n.out, s.cycles += n.cycles,
          s.age_count += n.age_count, s.age_total_us += n.age_total_us;
      s.qos_processed += n.qos_processed, s.qos_dropped += n.qos_dropped;
      s.pending_ms = n.pending_ms, s.queue_ms = n.queue_ms;
    }
    if (eos || enough(sum)) return true;
  }
  return false;
}
bool Never(const std::vector<MeterReading>&) { return false; }

}  // namespace

int main(int argc, char** argv) {
  gst_init(&argc, &argv);

  std::puts("-- buffers in and out, cycles; plan order");
  {
    auto p = Make(Chain({{"v", "videotestsrc", {{"num-buffers", "10"}}, {}},
                         {"i", "identity", {}, {}},
                         {"k", "fakesink", {}, {}}}));
    std::vector<MeterReading> sum;
    GPS_CHECK(Play(*p, sum, 5000, Never));
    GPS_CHECK_EQ(sum.size(), 3u);
    GPS_CHECK(sum[0].element == "v" && sum[0].in == 0 && sum[0].out == 10);
    GPS_CHECK(sum[1].element == "i" && sum[1].in == 10 && sum[1].out == 10 &&
              sum[1].cycles == 10);
    GPS_CHECK(sum[2].element == "k" && sum[2].in == 10 && sum[2].out == 0);
    GPS_CHECK(sum[1].queue_ms < 0 && sum[1].age_count == 0);
    GPS_CHECK(sum[2].pending_ms <
              0);  // no src pad: nothing it takes in waits for an output
  }

  std::puts("-- a queue's level; a live source's buffers have an age");
  {
    auto p = Make(Chain({{"v", "videotestsrc", {{"is-live", "true"}}, {}},
                         {"q", "queue", {}, {}},
                         {"k", "fakesink", {}, {}}}));
    std::vector<MeterReading> sum;
    GPS_CHECK(
        Play(*p, sum, 3000, [](const auto& s) { return s[0].age_count > 0; }));
    GPS_CHECK(sum[1].queue_ms >= 0 && sum[0].queue_ms < 0);
  }

  // The live source is inside a bin, as a camera's is in rtspsrc. What holds a
  // picture on the way makes it older by just that much.
  std::puts("-- a live source inside an element, and a known delay behind it");
  {
    gst::BinDefinition camera;
    camera.name = "gpsmetertestcamera";
    camera.type = "GpsMeterTestCamera";
    camera.long_name = camera.description = "A camera";
    camera.plan.elements = {{"v", "videotestsrc", {{"is-live", "true"}}, {}}};
    const std::string pad = model::OpenName("v", "src");
    camera.pads = {{pad, true, "video/x-raw"}};
    GPS_CHECK(!gst::PluginLoad(nullptr).Define(camera));
    Plan plan =
        Chain({{"c", "gpsmetertestcamera", {}, {}},
               {"q", "queue", {{"min-threshold-time", "200000000"}}, {}},
               {"i", "identity", {{"sleep-time", "20000"}}, {}},
               {"k", "fakesink", {}, {}}});
    plan.links[0].src.template_name = pad;
    auto p = Make(plan);
    std::vector<MeterReading> sum;
    GPS_CHECK(
        Play(*p, sum, 5000, [](const auto& s) { return s[2].age_count > 30; }));
    const auto age_ms = [&sum](size_t i) {
      return static_cast<double>(sum[i].age_total_us) / 1000 /
             static_cast<double>(sum[i].age_count);
    };
    const double source = age_ms(0), queue = age_ms(1) - source,
                 slow = age_ms(2) - age_ms(1);
    std::printf("   source %.1f ms, queue +%.1f ms, slow +%.1f ms\n", source,
                queue, slow);
    GPS_CHECK(source >= 0 && source < 30);
    // The newest picture's own 33 ms count as held.
    GPS_CHECK(queue > 160 && queue < 230);
    GPS_CHECK(slow > 19 && slow < 40);
  }

  std::puts("-- an element that begins to hold pictures: the sink hears of it");
  {
    GstElement* playing = nullptr;
    Plan plan = Chain({{"v", "videotestsrc", {{"is-live", "true"}}, {}},
                       {"mix", "compositor", {}, {}},
                       {"k", "fakesink", {{"sync", "true"}}, {}}});
    plan.links[0].sink.name = "sink_%u";
    plan.params = {{"held", "mix", "latency"}};
    gst::Options o;
    o.with_pipeline = [&playing](GstElement* made) { playing = made; };
    auto made = gst::LivePipeline::Create(plan, o);
    GPS_CHECK(made.pipeline != nullptr);
    GstElement* sink = gst_bin_get_by_name(GST_BIN(playing), "k");
    // What the sink waits, once the pipeline has said all it had to say.
    const auto waits = [&] {
      for (int i = 0; i < 10; ++i) made.pipeline->PollBus(50);
      return gst_base_sink_get_latency(GST_BASE_SINK(sink));
    };
    made.pipeline->Play();
    const GstClockTime before = waits();
    GPS_CHECK(!made.pipeline->SetParam("held", "300000000"));
    GPS_CHECK_EQ(waits(), before + 300 * GST_MSECOND);
    gst_object_unref(sink);
  }

  // parsebin and funnel, not decodebin and compositor: decodebin's pick
  // depends on the plugins there (DeepStream's nvjpegdec gives NVMM memory).
  std::puts("-- pads that come while it plays, src and sink");
  {
    Plan p = Chain({{"v", "videotestsrc", {{"num-buffers", "10"}}, {}},
                    {"e", "jpegenc", {}, {}},
                    {"d", "parsebin", {}, {}}});
    p.elements.push_back({"mix", "funnel", {}, {}});
    p.elements.push_back({"k", "fakesink", {}, {}});
    p.links.push_back({{"d", "src_%u", 0}, {"mix", "sink_%u"}, "", {}});
    p.links.push_back({{"mix", "src", -1}, {"k", "sink"}, "", {}});
    auto live = Make(p);
    std::vector<MeterReading> sum;
    GPS_CHECK(Play(*live, sum, 5000, Never));
    GPS_CHECK(sum[2].out == 10 && sum[3].in == 10);
  }

  std::puts(
      "-- a sink that drops late buffers tells so "
      "(examples/monitoring/03-qos-drops.conf)");
  {
    auto p = Make(Chain(
        {{"v", "videotestsrc", {{"is-live", "true"}}, {}},
         {"q", "queue", {{"max-size-buffers", "5"}}, {}},
         {"i", "identity", {{"sleep-time", "80000"}}, {}},
         {"k",
          "fakesink",
          {{"sync", "true"}, {"qos", "true"}, {"max-lateness", "1000000"}},
          {}}}));
    std::vector<MeterReading> sum;
    GPS_CHECK(Play(*p, sum, 5000,
                   [](const auto& s) { return s[3].qos_dropped > 0; }));
  }

  std::puts("-- not asked for: nothing is counted");
  {
    auto p = Make(Chain({{"v", "videotestsrc", {{"num-buffers", "3"}}, {}},
                         {"k", "fakesink", {}, {}}}),
                  false);
    std::vector<MeterReading> sum;
    GPS_CHECK(Play(*p, sum, 5000, Never));
    GPS_CHECK(sum.empty());
  }
  return gps::testing::Finish("meter_test");
}
