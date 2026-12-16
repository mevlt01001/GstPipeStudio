// playing.cc – the tools that play something to measure it: the document, or a
// media file. See table.h.
// SPDX-License-Identifier: MIT
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <variant>
#include <vector>

#include "ai/tools/table.h"
#include "ai/tools/tools.h"
#include "engine/api/api.h"
#include "engine/policy/policy.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "os/files/files.h"
#include "wire/wire.h"

namespace gps::ai {
namespace {

using Milliseconds =
    std::chrono::duration<double, std::chrono::milliseconds::period>;

constexpr double kMinProbeMs = 200, kMaxProbeMs = 60'000, kProbeMs = 1500;
constexpr double kReadMs = 10'000;  // how long a media file may be read

Answer no(const std::string& why) { return {why, false}; }

// What a run's samples come to: the times of the last whole one (the one before
// its end's, which holds only the rest, often nothing), the counts of all
// together.
class Samples : public engine::RunObserver {
 public:
  void log(const std::string&) override {}
  void sample(const engine::MetricsSample& sample) override {
    std::lock_guard<std::mutex> lock(mutex_);
    before_ = last_.empty() ? sample.elements : last_;
    last_ = sample.elements;
    sum_.resize(last_.size());
    for (size_t i = 0; i < last_.size();
         ++i) {  // each names the plan's elements, in its order
      for (auto count : {&engine::ElementMetrics::input_buffers,
                         &engine::ElementMetrics::output_buffers,
                         &engine::ElementMetrics::qos_processed,
                         &engine::ElementMetrics::qos_dropped}) {
        sum_[i].*count += last_[i].*count;
      }
    }
  }
  void finished(const engine::RunResult&) override {}
  std::vector<engine::ElementMetrics> all() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (size_t i = 0; i < before_.size() && i < sum_.size(); ++i) {
      auto& e = sum_[i];
      engine::ElementMetrics whole = before_[i];
      whole.input_buffers = e.input_buffers;
      whole.output_buffers = e.output_buffers;
      whole.qos_processed = e.qos_processed;
      whole.qos_dropped = e.qos_dropped;
      e = whole;
    }
    return sum_;
  }

 private:
  std::mutex mutex_;
  std::vector<engine::ElementMetrics> before_, last_, sum_;
};

wire::Probe play(engine::Engine& engine, const model::Plan& plan, double ms,
                 const Stop& stop) {
  engine::RunOptions options;
  options.measure = true;
  const auto samples = std::make_shared<Samples>();
  const auto began = std::chrono::steady_clock::now();
  engine::RunHandle run = engine.run(plan, {}, options, samples);
  const auto result = run.WaitUntil(
      [&] {
        return stop() ||
               std::chrono::steady_clock::now() - began >= Milliseconds(ms);
      },
      engine::policy::kStopPollMs);
  return {result, samples->all()};
}

}  // namespace

Answer ProbePipelineMetrics(const Studio& studio, const json::Value& arguments,
                            const Stop& stop) {
  const model::Graph& g = studio.session.graph();
  if (g.elements().empty() && g.templates().empty()) {
    return no("Cannot probe empty pipeline");
  }
  const auto planned = studio.session.plan();
  if (auto* why = std::get_if<std::string>(&planned)) return no(*why);
  const double ms = std::clamp(number(arguments, "durationMs", kProbeMs),
                               kMinProbeMs, kMaxProbeMs);
  return {wire::ToJson(
      play(studio.engine, std::get<model::Plan>(planned), ms, stop))};
}

// The file is taken apart into its streams, and each is read to its end.
Answer InspectMedia(const Studio& studio, const json::Value& arguments,
                    const Stop& stop) {
  wire::Media media;
  media.path = text(arguments, "path");
  const auto size = os::SizeOf(media.path);
  if (const auto* why = std::get_if<std::string>(&size)) {
    return no("cannot read " + media.path + ": " + *why);
  }
  media.bytes = static_cast<std::uint64_t>(std::get<std::int64_t>(size));

  model::Plan plan;
  plan.elements = {{"file", "filesrc", {{"location", media.path}}, {}},
                   {"streams", "parsebin", {}, {}}};
  plan.links = {{{"file", "src", -1}, {"streams", "sink"}, "", {}}};
  const engine::Report seen =
      studio.engine.validate(plan, {}, engine::CancelToken(stop));
  for (const engine::PadReport& pad : seen.pads) {
    const auto key = model::SrcFromText(pad.element, pad.identity);
    if (pad.element != "streams" || !pad.is_src || !key) continue;
    const std::string end = "end" + std::to_string(media.streams.size());
    plan.elements.push_back(
        {end, "fakesink", {{"sync", "false"}, {"async", "false"}}, {}});
    plan.links.push_back({*key, {end, "sink"}, "", {}});
    media.streams.push_back({pad.caps, 0});
  }
  if (media.streams.empty()) {
    return no(media.path + (seen.message.empty() ? ": no media was found in it"
                                                 : ": " + seen.message));
  }

  const wire::Probe read = play(studio.engine, plan, kReadMs, stop);
  media.result = read.result;
  for (size_t i = 0; i + 2 < read.elements.size() && i < media.streams.size();
       ++i) {
    media.streams[i].buffers = read.elements[i + 2].input_buffers;
  }
  return {wire::ToJson(media)};
}

}  // namespace gps::ai
