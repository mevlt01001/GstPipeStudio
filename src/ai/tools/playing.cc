// playing.cc – the tools that play something to measure it: the document, or a
// media file. See table.h.
// SPDX-License-Identifier: MIT
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "ai/tools/table.h"
#include "ai/tools/tools.h"
#include "engine/api/api.h"
#include "engine/explain/explain.h"
#include "engine/policy/policy.h"
#include "model/catalog/catalog.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "os/clock/clock.h"
#include "os/files/files.h"
#include "wire/wire.h"

namespace gps::ai {
namespace {

constexpr double kMinProbeMs = 200, kMaxProbeMs = 60'000, kProbeMs = 3000;
constexpr double kReadMs = 10'000;  // how long a media file may be read

Answer No(const std::string& why) { return {why, false}; }

// What a run's samples come to: the times of the last whole one (the one before
// its end's, which holds only the rest, often nothing), the counts of all
// together.
class Samples : public engine::RunObserver {
 public:
  explicit Samples(const model::Plan& plan) : explainer_(plan) {}
  void Log(const std::string&) override {}
  void Sample(const engine::MetricsSample& sample) override {
    std::lock_guard<std::mutex> lock(mutex_);
    explainer_.Add(sample);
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
      if (last_[i].lost_buffers >= 0) {  // a queue's
        sum_[i].lost_buffers = std::max<std::int64_t>(sum_[i].lost_buffers, 0) +
                               last_[i].lost_buffers;
      }
    }
  }
  void Finished(const engine::RunResult&) override {}
  std::optional<engine::Explanation> why() {
    std::lock_guard<std::mutex> lock(mutex_);
    return explainer_.Now();
  }
  std::vector<engine::ElementMetrics> all() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (size_t i = 0; i < before_.size() && i < sum_.size(); ++i) {
      auto& e = sum_[i];
      engine::ElementMetrics whole = before_[i];
      whole.input_buffers = e.input_buffers;
      whole.output_buffers = e.output_buffers;
      whole.qos_processed = e.qos_processed;
      whole.qos_dropped = e.qos_dropped;
      whole.lost_buffers = e.lost_buffers;
      e = whole;
    }
    return sum_;
  }

 private:
  std::mutex mutex_;
  engine::Explainer explainer_;
  std::vector<engine::ElementMetrics> before_, last_, sum_;
};

wire::Probe Play(engine::Engine& engine, const model::Plan& plan, double ms,
                 const Stop& stop) {
  engine::RunOptions options;
  options.measure = true;
  const auto samples = std::make_shared<Samples>(plan);
  const os::Moment began = os::Now();
  engine::RunHandle run = engine.Run(plan, {}, options, samples);
  const auto result =
      run.WaitUntil([&] { return stop() || os::MsSince(began) >= ms; },
                    engine::policy::kStopPollMs);
  return {result, samples->all(), samples->why()};
}

// A file that is there and that playing the plan would write over; "" for none.
// A recorder's many files go by a pattern: door-%05d.mp4.
std::string GoesOver(engine::Catalog& catalog, const model::Plan& plan) {
  for (const model::Plan::Element& e : plan.elements) {
    const auto location = e.props.find("location");
    if (location == e.props.end()) continue;
    const auto factory = catalog.Factory(e.factory);
    const auto* info = std::get_if<model::FactoryInfo>(&factory);
    if (!info || info->entry.klass.find("Sink") == std::string::npos) continue;
    const std::string path = os::AbsolutePath(location->second);
    const size_t number = path.find('%');
    if (number == std::string::npos) {
      if (os::Exists(path) && !os::IsFolder(path)) return path;
      continue;
    }
    const std::string folder = os::FolderOf(path);
    const std::string before = path.substr(0, number);
    const size_t letter = path.find_first_of("dux", number);
    const std::string after =
        letter == std::string::npos ? "" : path.substr(letter + 1);
    for (const std::string& there : os::FilesIn(folder, after)) {
      if (there.starts_with(before)) return there;
    }
  }
  return "";
}

}  // namespace

Answer ProbePipelineMetrics(const Studio& studio, const json::Value& arguments,
                            const Stop& stop) {
  const model::Graph& g = studio.session.graph();
  if (g.elements().empty() && g.templates().empty()) {
    return No("Cannot probe empty pipeline");
  }
  const auto planned = studio.session.Plan();
  if (auto* why = std::get_if<std::string>(&planned)) return No(*why);
  if (!Flag(arguments, "overwrite", false)) {
    const std::string there =
        GoesOver(studio.engine, std::get<model::Plan>(planned));
    if (!there.empty()) {
      return No(there +
                " is there already, and playing would write over it. Ask the "
                "user, then give overwrite, or change the sink's location");
    }
  }
  const double ms = std::clamp(Number(arguments, "durationMs", kProbeMs),
                               kMinProbeMs, kMaxProbeMs);
  return {wire::ToJson(
      Play(studio.engine, std::get<model::Plan>(planned), ms, stop))};
}

// The file is taken apart into its streams, and each is read to its end.
Answer InspectMedia(const Studio& studio, const json::Value& arguments,
                    const Stop& stop) {
  wire::Media media;
  media.path = Text(arguments, "path");
  const auto size = os::SizeOf(media.path);
  if (const auto* why = std::get_if<std::string>(&size)) {
    return No("cannot read " + media.path + ": " + *why);
  }
  media.bytes = static_cast<std::uint64_t>(std::get<std::int64_t>(size));

  model::Plan plan;
  plan.elements = {{"file", "filesrc", {{"location", media.path}}, {}},
                   {"streams", "parsebin", {}, {}}};
  plan.links = {{{"file", "src", -1}, {"streams", "sink"}, "", {}}};
  const engine::Report seen =
      studio.engine.Validate(plan, {}, engine::CancelToken(stop));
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
    return No(media.path + (seen.message.empty() ? ": no media was found in it"
                                                 : ": " + seen.message));
  }

  const wire::Probe read = Play(studio.engine, plan, kReadMs, stop);
  media.result = read.result;
  for (size_t i = 0; i + 2 < read.elements.size() && i < media.streams.size();
       ++i) {
    media.streams[i].buffers = read.elements[i + 2].input_buffers;
  }
  return {wire::ToJson(media)};
}

}  // namespace gps::ai
