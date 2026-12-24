// trend.cc – see trend.h.
// SPDX-License-Identifier: MIT
#include "doc/trend/trend.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <deque>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "engine/api/api.h"

namespace gps::doc {
namespace {

constexpr double kReadableMs = 1000;
// One picture in 45 ms is not 22 a second.
constexpr double kShortestMs = 100;

}  // namespace

std::array<Metric, kMetricCount> AllMetrics() {
  return {Metric::kInputRate, Metric::kOutputRate, Metric::kProcessing,
          Metric::kWaiting,   Metric::kLost,       Metric::kPending,
          Metric::kQueue,     Metric::kAge,        Metric::kDrop};
}

std::string_view TitleOf(Metric metric) {
  switch (metric) {
    case Metric::kProcessing:
      return "Works for";
    case Metric::kWaiting:
      return "Waits for";
    case Metric::kPending:
      return "Busy for";
    case Metric::kDrop:
      return "Dropped";
    case Metric::kLost:
      return "Lost";
    case Metric::kAge:
      return "Late by";
    case Metric::kQueue:
      return "Holds";
    case Metric::kInputRate:
      return "In";
    case Metric::kOutputRate:
      return "Out";
  }
  return "";
}

std::string_view UnitOf(Metric metric) {
  switch (metric) {
    case Metric::kDrop:
      return "%";
    case Metric::kLost:
    case Metric::kInputRate:
    case Metric::kOutputRate:
      return "/s";
    default:
      return "ms";
  }
}

std::string_view WhatOf(Metric metric) {
  switch (metric) {
    case Metric::kProcessing:
      return "How long the element works on a picture (or a piece of sound): "
             "from one coming in to the next one going out. A rising line is "
             "an element that falls behind.";
    case Metric::kWaiting:
      return "Queues: how long a picture stays in it. A long wait means that "
             "what comes after the queue is slow, not the queue.";
    case Metric::kPending:
      return "How long the picture that is in the element now has been there.";
    case Metric::kDrop:
      return "Of the pictures that came, how many the element threw away "
             "because they came too late. Above zero, pictures are lost.";
    case Metric::kLost:
      return "Queues: how many pictures it throws away each second because it "
             "is full, which its leaky property allows. Above zero, what comes "
             "after it is too slow.";
    case Metric::kAge:
      return "Cameras and other live sources: how late a picture leaves the "
             "element, against the clock. What a viewer sees as delay.";
    case Metric::kQueue:
      return "Queues: how much time of pictures it holds. When it grows, what "
             "comes after it is too slow.";
    case Metric::kInputRate:
      return "How many pictures (or pieces of sound) come in each second.";
    case Metric::kOutputRate:
      return "How many pictures (or pieces of sound) go out each second.";
  }
  return "";
}

std::string Number(double value) {
  if (value < 0 || !std::isfinite(value)) return "—";
  if (value == 0) return "0";
  // Three figures: as many decimals as that leaves, three at most.
  const int whole = static_cast<int>(std::floor(std::log10(value)));
  const int decimals = std::clamp(2 - whole, 0, 3);
  std::array<char, 48> text{};
  const auto [end, error] =
      std::to_chars(text.data(), text.data() + text.size(), value,
                    std::chars_format::fixed, decimals);
  if (error != std::errc()) return "—";
  std::string out(text.data(), end);
  if (out.find('.') != std::string::npos) {  // "3.00" says no more than "3"
    out.erase(out.find_last_not_of('0') + 1);
    if (out.back() == '.') out.pop_back();
  }
  return out == "0" ? "<0.001" : out;
}

std::string Said(Metric metric, double value) {
  const std::string number = Number(value);
  return number == "—" ? "" : number + " " + std::string(UnitOf(metric));
}

double ScaleTop(double highest) {
  if (!(highest > 0) || !std::isfinite(highest)) return 1;
  const double power = std::pow(10.0, std::floor(std::log10(highest)));
  for (double step : {1.0, 2.0, 2.5, 5.0, 10.0}) {
    if (step * power >= highest * (1 - 1e-9)) return step * power;
  }
  return 10 * power;
}

void Trend::Clear() { *this = Trend(); }

void Trend::Add(const engine::MetricsSample& sample) {
  // Counts are since the sample before, or since the run began.
  const double seconds = (sample.elapsed_ms - last_elapsed_ms_) / 1000;
  last_elapsed_ms_ = sample.elapsed_ms;
  // What was left when the run ended: too short a time to tell a rate by.
  if (seconds * 1000 < kShortestMs) return;
  rows_.clear();
  for (const engine::ElementMetrics& m : sample.elements) {
    Row row{m.element, {}, m.qos_processed, m.qos_dropped};
    row.point.ms = sample.elapsed_ms;
    const auto set = [&row](Metric metric, double value) {
      row.point.values[static_cast<std::size_t>(metric)] = value;
    };
    set(Metric::kProcessing, m.processing_ms);
    set(Metric::kWaiting, m.waiting_ms);
    set(Metric::kPending, m.pending_ms);
    set(Metric::kDrop, m.drop_rate_percent);
    set(Metric::kAge, m.age_ms);
    set(Metric::kQueue, m.queue_ms);
    if (seconds > 0) {
      set(Metric::kInputRate, static_cast<double>(m.input_buffers) / seconds);
      set(Metric::kOutputRate, static_cast<double>(m.output_buffers) / seconds);
      if (m.lost_buffers >= 0) {
        set(Metric::kLost, static_cast<double>(m.lost_buffers) / seconds);
      }
    }
    for (const Metric metric : AllMetrics()) {
      if (!without_.contains({m.element, metric})) continue;
      row.point.values[static_cast<std::size_t>(metric)] = -1;
    }
    std::deque<Point>& kept = kept_[m.element];
    if (kept.empty()) order_.push_back(m.element);
    kept.push_back(row.point);
    if (kept.size() > kKept) kept.pop_front();
    rows_.push_back(std::move(row));
  }
}

std::vector<Trend::Timed> Trend::Series(const std::string& element,
                                        Metric metric) const {
  std::vector<Timed> out;
  const auto it = kept_.find(element);
  if (it == kept_.end()) return out;
  for (const Point& p : it->second) out.push_back({p.ms, p.of(metric)});
  return out;
}

double Trend::Lately(const std::string& element, Metric metric) const {
  const std::vector<Timed> all = Series(element, metric);
  double sum = 0;
  int count = 0;
  for (auto it = all.rbegin();
       it != all.rend() && all.back().ms - it->ms < kReadableMs; ++it) {
    if (it->value < 0) continue;
    sum += it->value;
    ++count;
  }
  return count > 0 ? sum / count : -1;
}

}  // namespace gps::doc
