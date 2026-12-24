// explain_test.cc – which sentence which numbers give, and which edit helps.
// SPDX-License-Identifier: MIT
#include "engine/explain/explain.h"

#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "model/plan/plan.h"
#include "testing/check.h"

using gps::engine::ElementMetrics;
using gps::engine::Explainer;
using gps::engine::Explanation;
using gps::engine::MetricsSample;
using gps::engine::QueueAfter;
using gps::engine::SetProperty;
using gps::model::Plan;
using Kind = gps::engine::Explanation::Kind;

namespace {

// "a=x264enc" is an element; each leads to the next.
Plan Chain(const std::vector<std::string>& elements) {
  Plan plan;
  for (const std::string& e : elements) {
    const std::size_t is = e.find('=');
    plan.elements.push_back({e.substr(0, is), e.substr(is + 1), {}, {}});
    if (plan.elements.size() > 1) {
      plan.links.push_back(
          {{plan.elements[plan.elements.size() - 2].name, "src", -1},
           {plan.elements.back().name, "sink"},
           "",
           {}});
    }
  }
  return plan;
}

// One that works ms for each of n pictures in a quarter of a second.
ElementMetrics Works(const std::string& name, double ms, std::uint64_t n,
                     int thread = 1) {
  ElementMetrics m;
  m.element = name;
  m.processing_ms = ms;
  m.processing_cycles = m.input_buffers = m.output_buffers = n;
  m.in_thread = m.out_thread = thread;
  return m;
}
ElementMetrics Source(const std::string& name, std::uint64_t n,
                      bool live = false) {
  ElementMetrics m;
  m.element = name;
  m.output_buffers = n;
  m.out_thread = 1;
  if (live) m.age_ms = 2;
  return m;
}
ElementMetrics Sink(const std::string& name, std::uint64_t n) {
  ElementMetrics m;
  m.element = name;
  m.input_buffers = n;
  m.in_thread = 1;
  return m;
}
ElementMetrics Queue(const std::string& name, std::uint64_t in,
                     std::uint64_t lost, double full) {
  ElementMetrics m;
  m.element = name;
  m.input_buffers = in;
  m.output_buffers = in - lost;
  m.lost_buffers = lost;
  m.queue_full = full;
  m.in_thread = 1;
  m.out_thread = 2;
  return m;
}

std::optional<Explanation> After(const Plan& plan, double seconds,
                                 const std::vector<ElementMetrics>& each) {
  Explainer explainer(plan);
  for (double ms = 250; ms <= 1000 * seconds; ms += 250) {
    explainer.Add(MetricsSample{ms, each});
  }
  return explainer.Now();
}

void Show(const std::optional<Explanation>& said) {
  std::printf("   %s | %s\n", said ? said->what.c_str() : "(nothing yet)",
              said ? said->help.c_str() : "");
}

bool Says(const std::optional<Explanation>& said, Kind kind,
          const std::string& element, const std::string& what) {
  Show(said);
  return said && said->kind == kind && said->element == element &&
         said->what.find(what) != std::string::npos;
}

}  // namespace

int main() {
  const Plan encode = Chain(
      {"src=videotestsrc", "conv=videoconvert", "enc=x264enc", "out=fakesink"});

  std::puts("-- too early; then it keeps up, and which is the busiest");
  const std::vector<ElementMetrics> easy = {
      Source("src", 8), Works("conv", 2, 8), Works("enc", 10, 8),
      Sink("out", 8)};
  GPS_CHECK(!After(encode, 1, easy));
  auto said = After(encode, 5, easy);
  GPS_CHECK(Says(said, Kind::kFine, "", "The busiest is enc"));
  GPS_CHECK(said->what.find("38 %") != std::string::npos);
  GPS_CHECK(said->help.empty() && said->remedy.index() == 0);

  std::puts("-- nothing is lost: what sets the pace, and a faster setting");
  said = After(encode, 5,
               {Source("src", 5), Works("conv", 2, 5), Works("enc", 47, 5),
                Sink("out", 5)});
  GPS_CHECK(
      Says(said, Kind::kPace, "enc", "enc sets the pace: it needs 47 ms"));
  GPS_CHECK(said->what.find("so 21 a second") != std::string::npos);
  GPS_CHECK(said->remedy == gps::engine::Remedy(SetProperty{
                                "enc", "speed-preset", "ultrafast"}));
  Plan faster = encode;
  faster.elements[2].props["speed-preset"] = "ultrafast";
  said = After(faster, 5,
               {Source("src", 5), Works("conv", 2, 5), Works("enc", 47, 5),
                Sink("out", 5)});
  Show(said);
  GPS_CHECK(said && said->remedy.index() == 0 &&
            said->help.find("Smaller pictures") == 0);

  std::puts("-- one that waits on purpose: smaller pictures would not help");
  Plan waits = Chain({"src=videotestsrc", "slow=identity", "out=fakesink"});
  waits.elements[1].props["sleep-time"] = "80000";
  const std::vector<ElementMetrics> slowed = {
      Source("src", 3, true), Works("slow", 80, 3), Sink("out", 3)};
  said = After(waits, 5, slowed);
  GPS_CHECK(Says(said, Kind::kTrouble, "slow", "it needs 80 ms"));
  GPS_CHECK(said->help.find("on purpose") != std::string::npos);
  GPS_CHECK(said->remedy ==
            gps::engine::Remedy(SetProperty{"slow", "sleep-time", "0"}));

  std::puts("-- two that share a thread: a queue between them");
  const Plan two = Chain({"src=v4l2src", "scale=videoscale",
                          "conv=videoconvert", "enc=x264enc", "out=fakesink"});
  said = After(two, 5,
               {Source("src", 5, true), Works("scale", 3, 5),
                Works("conv", 24, 5), Works("enc", 23, 5), Sink("out", 5)});
  GPS_CHECK(Says(said, Kind::kTrouble, "conv",
                 "conv and enc cannot keep up: they share a thread and need "
                 "50 ms together"));
  GPS_CHECK(said->remedy ==
            gps::engine::Remedy(QueueAfter{{"conv", "src", -1}}));
  GPS_CHECK(said->help.find("about 37 a second") != std::string::npos);

  std::puts("-- the same two in threads of their own: each keeps up");
  said = After(two, 5,
               {Source("src", 7, true), Works("scale", 3, 7),
                Works("conv", 24, 7), Works("enc", 23, 7, 2), Sink("out", 7)});
  GPS_CHECK(Says(said, Kind::kFine, "", "The busiest is conv"));

  std::puts("-- a leaky queue throws away what the next one cannot take");
  const Plan leaky =
      Chain({"src=v4l2src", "q=queue", "infer=nvinfer", "out=fakesink"});
  const auto infer = [](int in, int out) {
    ElementMetrics m = Works("infer", 55, 4, 2);
    m.in_thread = in;
    m.out_thread = out;
    return m;
  };
  said = After(leaky, 5,
               {Source("src", 8, true), Queue("q", 8, 4, 0.5), infer(2, 2),
                Sink("out", 4)});
  GPS_CHECK(Says(said, Kind::kTrouble, "infer", "q throws 16 a second away"));
  GPS_CHECK(said->remedy ==
            gps::engine::Remedy(SetProperty{"infer", "interval", "1"}));

  std::puts("-- threads of its own: blamed only when something waits for it");
  said = After(leaky, 5,
               {Source("src", 4, true), Queue("q", 4, 0, 0), infer(2, 3),
                Sink("out", 4)});
  GPS_CHECK(Says(said, Kind::kFine, "", "It keeps up"));
  said = After(leaky, 5,
               {Source("src", 4, true), Queue("q", 4, 0, 1), infer(2, 3),
                Sink("out", 4)});
  GPS_CHECK(Says(said, Kind::kTrouble, "infer", "infer cannot keep up"));

  std::puts("-- lost, but nothing measured is slow; the sink leaves out");
  said = After(leaky, 5,
               {Source("src", 8, true), Queue("q", 8, 4, 0.5),
                Works("infer", 1, 4, 2), Sink("out", 4)});
  GPS_CHECK(Says(said, Kind::kTrouble, "q", "q throws away 16 of 32 a second"));
  ElementMetrics late = Sink("out", 8);
  late.qos_dropped = 2;
  late.qos_processed = 6;
  said =
      After(encode, 5,
            {Source("src", 8), Works("conv", 2, 8), Works("enc", 3, 8), late});
  GPS_CHECK(Says(said, Kind::kTrouble, "out", "out leaves out 25 %"));
  GPS_CHECK(said->remedy ==
            gps::engine::Remedy(SetProperty{"out", "sync", "false"}));

  std::puts("-- one that waits for others or for the clock is not slow");
  said = After(Chain({"src=v4l2src", "mix=compositor", "out=fakesink"}), 5,
               {Source("src", 8, true), Works("mix", 31, 8), Sink("out", 8)});
  GPS_CHECK(Says(said, Kind::kFine, "", "It keeps up."));

  std::puts("-- nothing came since it began: the engine's own sentence");
  const Plan camera = Chain({"cam=rtspsrc", "infer=nvinfer", "out=fakesink"});
  const std::vector<ElementMetrics> nothing = {
      Source("cam", 0), Works("infer", -1, 0), Sink("out", 0)};
  GPS_CHECK(!After(camera, 4, nothing));
  Explainer silent(camera);
  silent.Add({5250, nothing, {"cam", "Nothing came from cam in 5 s."}});
  GPS_CHECK(Says(silent.Now(), Kind::kTrouble, "cam", "Nothing came from cam"));

  std::puts("-- it came and comes no longer");
  Explainer gone(camera);
  for (double ms = 250; ms <= 9000; ms += 250) {
    const std::uint64_t n = ms <= 3000 ? 8 : 0;
    ElementMetrics cam = Source("cam", n, true);
    gone.Add({ms, {cam, Works("infer", 5, n), Sink("out", n)}});
  }
  GPS_CHECK(Says(gone.Now(), Kind::kTrouble, "cam",
                 "Nothing has come from cam for 6 seconds"));

  std::puts("-- without a picture it is never said to keep up");
  Explainer still(encode);
  for (double ms = 250; ms <= 9000; ms += 250) {
    const std::uint64_t n = ms <= 250 ? 1 : 0;
    still.Add({ms, {Source("src", n), Works("enc", 5, n), Sink("out", n)}});
    const auto now = still.Now();
    GPS_CHECK(!now || now->kind == Kind::kTrouble);
  }
  GPS_CHECK(
      Says(still.Now(), Kind::kTrouble, "", "Nothing has moved for 9 seconds"));

  std::puts("-- sound is no picture; an element the plan does not know");
  said = After(Chain({"src=audiotestsrc", "enc=opusenc", "out=fakesink"}), 5,
               {Source("src", 50), Works("enc", 4.96, 50), Sink("out", 50),
                Works("nobody", 9, 9)});
  GPS_CHECK(Says(said, Kind::kPace, "enc", "5 ms for each piece of sound"));
  GPS_CHECK(!Explainer(Plan{}).Now());
  return gps::testing::Finish("explain_test");
}
