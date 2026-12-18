// trend.cc – see trend.h.
// SPDX-License-Identifier: MIT
#include "doc/trend/trend.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <deque>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "engine/api/api.h"

namespace gps::doc {

std::array<Metric, kMetricCount> AllMetrics() {
  return {Metric::kProcessing, Metric::kPending, Metric::kDrop,
          Metric::kAge,        Metric::kQueue,   Metric::kInputRate,
          Metric::kOutputRate};
}

std::string_view NameOf(Metric metric) {
  switch (metric) {
    case Metric::kProcessing:
      return "Processing (ms)";
    case Metric::kPending:
      return "Pending (ms)";
    case Metric::kDrop:
      return "Drop (%)";
    case Metric::kAge:
      return "Age (ms)";
    case Metric::kQueue:
      return "Queue (ms)";
    case Metric::kInputRate:
      return "Input (buffers/s)";
    case Metric::kOutputRate:
      return "Output (buffers/s)";
  }
  return "";
}

std::string Number(double value) {
  if (value < 0 || !std::isfinite(value)) return "—";
  std::array<char, 32> text{};
  std::snprintf(text.data(), text.size(), "%.1f", value);
  return text.data();
}

void Trend::Clear() { *this = Trend(); }

void Trend::Add(const engine::MetricsSample& sample) {
  // Counts are since the sample before, or since the run began.
  const double seconds = (sample.elapsed_ms - last_elapsed_ms_) / 1000;
  last_elapsed_ms_ = sample.elapsed_ms;
  rows_.clear();
  for (const engine::ElementMetrics& m : sample.elements) {
    Row row{m.element, {}, m.qos_processed, m.qos_dropped};
    row.point.values = {m.processing_ms,
                        m.pending_ms,
                        m.drop_rate_percent,
                        m.age_ms,
                        m.queue_ms,
                        -1,
                        -1};
    if (seconds > 0) {
      row.point.values[static_cast<std::size_t>(Metric::kInputRate)] =
          static_cast<double>(m.input_buffers) / seconds;
      row.point.values[static_cast<std::size_t>(Metric::kOutputRate)] =
          static_cast<double>(m.output_buffers) / seconds;
    }
    std::deque<Point>& kept = kept_[m.element];
    if (kept.empty()) order_.push_back(m.element);
    kept.push_back(row.point);
    if (kept.size() > kKept) kept.pop_front();
    rows_.push_back(std::move(row));
  }
}

std::vector<double> Trend::Series(const std::string& element,
                                  Metric metric) const {
  std::vector<double> out;
  const auto it = kept_.find(element);
  if (it == kept_.end()) return out;
  for (const Point& p : it->second) out.push_back(p.of(metric));
  return out;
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
      if (w.many) {  // v2's words for a template's box
        name[0] = static_cast<char>(std::tolower(name[0]));
        name = "Max " + name;
      }
      const double v = w.point.of(m);
      return name + "  " + Number(v) + (v < 0 ? "" : unit);
    };
    notes[entry.first] = {line("Processing", Metric::kProcessing, " ms"),
                          line("Drop", Metric::kDrop, " %"),
                          line("Age", Metric::kAge, " ms")};
  }
  return notes;
}

}  // namespace gps::doc
