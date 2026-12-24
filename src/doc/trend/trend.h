// trend.h – a run's samples, kept for the window to show.
// Secret: what is kept of a run (the last kKept samples of each element), how a
// rate is made of counts, what each number is called and what it means, and how
// a measured number is written and scaled.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_TREND_TREND_H_
#define GPS_DOC_TREND_TREND_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "engine/api/api.h"

namespace gps::doc {

enum class Metric {
  kProcessing,
  kWaiting,
  kPending,
  kDrop,
  kLost,
  kAge,
  kQueue,
  kInputRate,
  kOutputRate
};
inline constexpr std::size_t kMetricCount = 9;
std::array<Metric, kMetricCount> AllMetrics();  // as they are listed
std::string_view TitleOf(Metric metric);        // "Works for"
std::string_view UnitOf(Metric metric);         // "ms"
// What the number tells, in a sentence for someone new to GStreamer.
std::string_view WhatOf(Metric metric);
// Three figures at most, never in the locale's way: "28.0", "1.25",
// "0.042", "1250"; "0" for zero; "—" when it is unknown (negative).
std::string Number(double value);
std::string Said(Metric metric, double value);  // "6.1 ms"; "": unknown
// The top of a chart's scale: 1, 2, 2.5 or 5 times a power of ten, at least
// highest; 1 when nothing above zero is known.
double ScaleTop(double highest);

// One element's numbers in one sample; a negative one is unknown.
struct Point {
  double ms = 0;  // the sample's time since the run began
  std::array<double, kMetricCount> values = Unknown();
  double of(Metric metric) const {
    return values[static_cast<std::size_t>(metric)];
  }
  static constexpr std::array<double, kMetricCount> Unknown() {
    std::array<double, kMetricCount> all{};
    all.fill(-1);
    return all;
  }
};
struct Row {
  std::string element;
  Point point;
  std::uint64_t qos_processed = 0, qos_dropped = 0;
};

class Trend {
 public:
  static constexpr std::size_t kKept = 120;  // 30 s of samples

  void Clear();
  // The element has no such number, whatever is counted: nothing comes into a
  // source. Until Clear.
  void Without(const std::string& element, Metric metric) {
    without_.emplace(element, metric);
  }
  // A sample over less than half the time of the one before is left out: the
  // rest that comes when the run ends.
  void Add(const engine::MetricsSample& sample);
  bool empty() const { return order_.empty(); }

  const std::vector<Row>& rows() const { return rows_; }  // the last sample
  // Every element heard, the first heard first.
  const std::vector<std::string>& elements() const { return order_; }
  // One element's number over the kept time, the oldest first.
  struct Timed {
    double ms;
    double value;  // negative: unknown then
    bool operator==(const Timed&) const = default;
  };
  std::vector<Timed> Series(const std::string& element, Metric metric) const;
  // The mean of the last second, as numbers that jump cannot be read; negative
  // when nothing is known of it.
  double Lately(const std::string& element, Metric metric) const;

 private:
  double last_elapsed_ms_ = 0;
  double last_seconds_ = 0;  // how long the last sample shown took
  std::set<std::pair<std::string, Metric>> without_;
  std::vector<Row> rows_;
  std::vector<std::string> order_;
  std::map<std::string, std::deque<Point>> kept_;
};

}  // namespace gps::doc

#endif  // GPS_DOC_TREND_TREND_H_
