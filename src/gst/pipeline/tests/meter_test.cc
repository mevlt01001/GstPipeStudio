// meter_test.cc – what ReadMeter() counts, real QoS messages included.
// SPDX-License-Identifier: MIT
#include "model/meter/meter.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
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
      s.waited_count += n.waited_count, s.waited_total_us += n.waited_total_us;
      s.lost = n.lost < 0 ? n.lost : std::max<std::int64_t>(s.lost, 0) + n.lost;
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

  // 30 pictures a second into a queue that keeps two, and 10 out of it: it
  // throws the rest away, the oldest or the newest.
  std::puts("-- a queue that is full loses pictures, and says how many");
  for (const char* leaky : {"downstream", "upstream"}) {
    auto p = Make(Chain(
        {{"v",
          "videotestsrc",
          {{"is-live", "true"}, {"num-buffers", "60"}},
          {}},
         {"q", "queue", {{"leaky", leaky}, {"max-size-buffers", "2"}}, {}},
         {"i", "identity", {{"sleep-time", "100000"}}, {}},
         {"k", "fakesink", {{"sync", "false"}}, {}}}));
    std::vector<MeterReading> sum;
    GPS_CHECK(Play(*p, sum, 10000, Never));
    const MeterReading &q = sum[1], &slow = sum[2];
    const double waited = static_cast<double>(q.waited_total_us) / 1000 /
                          static_cast<double>(q.waited_count);
    std::printf("   leaky=%s: in %d, out %d, lost %d, waited %.1f ms\n", leaky,
                static_cast<int>(q.in), static_cast<int>(q.out),
                static_cast<int>(q.lost), waited);
    GPS_CHECK_EQ(q.in, 60u);
    GPS_CHECK(q.out < 30);
    GPS_CHECK_EQ(q.lost, static_cast<std::int64_t>(q.in - q.out));
    GPS_CHECK_EQ(q.waited_count, q.out);
    // The oldest of two pictures 33 ms apart, or two places of 100 ms each.
    GPS_CHECK(waited > 20 && waited < 260);
    GPS_CHECK(q.cycles == 0 && q.pending_ms < 0);  // the slow one is behind it
    GPS_CHECK(slow.cycles == slow.in && slow.lost < 0 && sum[0].lost < 0);
  }

  std::puts("-- a queue that is full and not leaky makes them wait: none lost");
  for (const char* queue : {"queue", "queue2", "multiqueue"}) {
    Plan plan = Chain({{"v", "videotestsrc", {{"num-buffers", "20"}}, {}},
                       {"q", queue, {{"max-size-buffers", "2"}}, {}},
                       {"i", "identity", {{"sleep-time", "20000"}}, {}},
                       {"k", "fakesink", {{"sync", "false"}}, {}}});
    if (plan.elements[1].factory == "multiqueue") {
      plan.links[0].sink.name = "sink_%u";
      plan.links[1].src = {"q", "src_%u", 0};
    }
    auto p = Make(plan);
    std::vector<MeterReading> sum;
    bool lost = false;
    GPS_CHECK(Play(*p, sum, 10000, [&lost](const auto& s) {
      lost = lost || s[1].lost > 0;  // at no moment, not only at the end
      return false;
    }));
    std::printf("   %s: waited %.1f ms\n", queue,
                static_cast<double>(sum[1].waited_total_us) / 1000 /
                    static_cast<double>(sum[1].waited_count));
    GPS_CHECK(!lost && sum[1].lost == 0 && sum[1].out == 20 &&
              sum[1].waited_count == 20);
  }

  std::puts("-- what a flush empties is not lost");
  {
    GstElement* playing = nullptr;
    gst::Options o;
    o.meter = true;
    o.with_pipeline = [&playing](GstElement* made) { playing = made; };
    auto made = gst::LivePipeline::Create(
        // It might throw away, but has room for all.
        Chain({{"v", "videotestsrc", {{"is-live", "true"}}, {}},
               {"q",
                "queue",
                {{"leaky", "downstream"},
                 {"max-size-bytes", "0"},
                 {"max-size-time", "0"}},
                {}},
               {"i", "identity", {{"sleep-time", "100000"}}, {}},
               {"k", "fakesink", {{"sync", "false"}}, {}}}),
        o);
    GPS_CHECK(made.pipeline != nullptr);
    std::vector<MeterReading> sum;
    GPS_CHECK(Play(*made.pipeline, sum, 5000,
                   [](const auto& s) { return s[1].out > 5; }));
    GPS_CHECK(sum[1].in > sum[1].out + 5);  // these are emptied
    GPS_CHECK(gst_element_seek_simple(playing, GST_FORMAT_TIME,
                                      GST_SEEK_FLAG_FLUSH, 0));
    const auto before = sum[1].out;
    GPS_CHECK(Play(*made.pipeline, sum, 5000,
                   [before](const auto& s) { return s[1].out > before + 5; }));
    GPS_CHECK_EQ(sum[1].lost, std::int64_t{0});
  }

  std::puts("-- buffers that travel together are counted one by one");
  {
    auto p = Make(Chain({{"v", "videotestsrc", {{"num-buffers", "2"}}, {}},
                         {"r", "rtpvrawpay", {}, {}},
                         {"q", "queue", {}, {}},
                         {"k", "fakesink", {}, {}}}));
    std::vector<MeterReading> sum;
    GPS_CHECK(Play(*p, sum, 5000, Never));
    std::printf("   %d packets\n", static_cast<int>(sum[1].out));
    GPS_CHECK(sum[1].out > 100 && sum[2].in == sum[1].out &&
              sum[3].in == sum[1].out && sum[2].lost == 0);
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

  std::puts("-- a QoS message that tells no buffers is not counted");
  {
    GstElement* made = nullptr;
    gst::Options o;
    o.meter = true;
    o.with_pipeline = [&made](GstElement* pipeline) { made = pipeline; };
    auto created = gst::LivePipeline::Create(
        Chain({{"v", "videotestsrc", {{"num-buffers", "1"}}, {}},
               {"k", "fakesink", {}, {}}}),
        o);
    GPS_CHECK(created.pipeline != nullptr);
    GstElement* k = gst_bin_get_by_name(GST_BIN(made), "k");
    const auto tell = [k](GstFormat format, guint64 processed,
                          guint64 dropped) {
      GstMessage* m = gst_message_new_qos(GST_OBJECT(k), TRUE, 0, 0, 0, 0);
      gst_message_set_qos_stats(m, format, processed, dropped);
      gst_element_post_message(k, m);
    };
    tell(GST_FORMAT_TIME, 5, 5);               // nanoseconds, not buffers
    tell(GST_FORMAT_BUFFERS, G_MAXUINT64, 5);  // "not known"
    tell(GST_FORMAT_BUFFERS, 5, G_MAXUINT64);
    tell(GST_FORMAT_BUFFERS, 7, 2);
    tell(GST_FORMAT_BUFFERS, 9, 2);  // since the start: two more
    tell(GST_FORMAT_BUFFERS, 1, 1);  // it began again
    std::vector<MeterReading> sum;
    GPS_CHECK(Play(*created.pipeline, sum, 5000, Never));
    GPS_CHECK_EQ(sum[1].qos_processed, 10u);
    GPS_CHECK_EQ(sum[1].qos_dropped, 3u);
    gst_object_unref(k);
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
