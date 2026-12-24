// trend.cc – see trend.h.
// SPDX-License-Identifier: MIT
#include "doc/trend/trend.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <deque>
#include <map>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "engine/api/api.h"

namespace gps::doc {
namespace {

constexpr double kReadableMs = 1000;

}  // namespace

std::array<Metric, kMetricCount> AllMetrics() {
  return {Metric::kProcessing, Metric::kWaiting,   Metric::kPending,
          Metric::kDrop,       Metric::kLost,      Metric::kAge,
          Metric::kQueue,      Metric::kInputRate, Metric::kOutputRate};
}

std::string_view NameOf(Metric metric) {
  switch (metric) {
    case Metric::kProcessing:
      return "Processing (ms)";
    case Metric::kWaiting:
      return "Waiting (ms)";
    case Metric::kPending:
      return "Pending (ms)";
    case Metric::kDrop:
      return "Dropped (%)";
    case Metric::kLost:
      return "Lost (buffers/s)";
    case Metric::kAge:
      return "Latency (ms)";
    case Metric::kQueue:
      return "Queue (ms)";
    case Metric::kInputRate:
      return "Input (buffers/s)";
    case Metric::kOutputRate:
      return "Output (buffers/s)";
  }
  return "";
}

std::string_view TitleOf(Metric metric) {
  switch (metric) {
    case Metric::kProcessing:
      return "Processing";
    case Metric::kWaiting:
      return "Waiting";
    case Metric::kPending:
      return "Pending";
    case Metric::kDrop:
      return "Dropped";
    case Metric::kLost:
      return "Lost";
    case Metric::kAge:
      return "Latency";
    case Metric::kQueue:
      return "Queued";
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
      return "How long the element works on a buffer: from a buffer coming in "
             "to the next one going out. A rising line is the element falling "
             "behind. A queue does no work: look at Waiting.";
    case Metric::kWaiting:
      return "Queues only: how long a buffer stays in the queue. A long wait "
             "means that what comes after the queue is slow, not the queue.";
    case Metric::kPending:
      return "How long the buffer in the element now has waited to go out.";
    case Metric::kDrop:
      return "Of the buffers the element was told about by QoS, how many it "
             "threw away because they came too late. Above zero means lost "
             "frames.";
    case Metric::kLost:
      return "Queues only: how many buffers the queue throws away each second "
             "because it is full, which its leaky property allows. Above zero "
             "means that what comes after the queue is too slow.";
    case Metric::kAge:
      return "Live sources only: how long ago the buffers leaving the element "
             "arrived from the source. The delay a viewer sees, without what "
             "the camera and the network took before.";
    case Metric::kQueue:
      return "Queues only: how much time of data the queue holds. Growing "
             "means what comes after it is too slow.";
    case Metric::kInputRate:
      return "Buffers coming into the element each second.";
    case Metric::kOutputRate:
      return "Buffers leaving the element each second: for video, its frames "
             "per second.";
  }
  return "";
}

std::vector<Metric> ChartMetrics() {
  return {Metric::kOutputRate, Metric::kProcessing, Metric::kWaiting,
          Metric::kAge,        Metric::kDrop,       Metric::kLost};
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

std::map<std::string, std::vector<std::string>> Trend::Notes(
    const std::map<std::string, std::string>& owners) const {
  struct Worst {
    Point point;
    bool many = false;  // drawn for elements other than itself
  };
  std::map<std::string, Worst> boxes;
  for (const Row& row : rows_) {
    const auto owner = owners.find(row.element);
    const std::string& box =
        owner == owners.end() ? row.element : owner->second;
    Worst& w = boxes[box];
    w.many |= box != row.element;
    for (std::size_t i = 0; i < kMetricCount; ++i) {
      w.point.values[i] = std::max(w.point.values[i], row.point.values[i]);
    }
  }
  std::map<std::string, std::vector<std::string>> notes;
  for (const auto& entry : boxes) {
    const Worst& w = entry.second;  // a lambda below takes it
    const auto line = [&](std::string name, Metric m, const char* unit) {
      if (w.many) {  // a template's box
        name[0] = static_cast<char>(std::tolower(name[0]));
        name = "Max " + name;
      }
      const double v = w.point.of(m);
      return name + "  " + Number(v) + (v < 0 ? "" : unit);
    };
    const auto known = [&w](Metric m) { return w.point.of(m) >= 0; };
    const bool queue = known(Metric::kLost) && !known(Metric::kProcessing);
    // What a queue in a template's box lost is told before late frames.
    const bool lost = w.point.of(Metric::kLost) > 0 ||
                      (known(Metric::kLost) && !known(Metric::kDrop));
    notes[entry.first] = {queue
                              ? line("Waiting", Metric::kWaiting, " ms")
                              : line("Processing", Metric::kProcessing, " ms"),
                          lost ? line("Lost", Metric::kLost, " /s")
                               : line("Dropped", Metric::kDrop, " %"),
                          line("Latency", Metric::kAge, " ms")};
  }
  return notes;
}

std::string NotesHelp() {
  std::string text;
  for (const Metric m : {Metric::kProcessing, Metric::kWaiting, Metric::kDrop,
                         Metric::kLost, Metric::kAge}) {
    if (!text.empty()) text += "\n\n";
    text += std::string(TitleOf(m)) + ": " + std::string(WhatOf(m));
  }
  return text + "\n\n— means it was not measured.";
}

}  // namespace gps::doc
