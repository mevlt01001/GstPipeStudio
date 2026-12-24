// trend.h – a run's samples, kept for the window to show.
// Secret: what is kept of a run (the last kKept samples of each element), how a
// rate is made of counts, what a box shows of the elements drawn in it (their
// worst), which numbers are worth a chart and what each means, and how a
// measured number is written and scaled.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_TREND_TREND_H_
#define GPS_DOC_TREND_TREND_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <string_view>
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
std::array<Metric, kMetricCount> AllMetrics();
std::string_view NameOf(Metric metric);   // "Processing (ms)": a column
std::string_view TitleOf(Metric metric);  // "Processing": a chart
std::string_view UnitOf(Metric metric);   // "ms"
// What the number tells, in a sentence for someone new to GStreamer.
std::string_view WhatOf(Metric metric);
// The numbers worth watching on a chart, the most telling first; the rest
// (pending, queued, input rate) only in the table.
std::vector<Metric> ChartMetrics();
// Three figures at most, never in the locale's way: "28.0", "1.25",
// "0.042", "1250"; "0" for zero; "—" when it is unknown (negative).
std::string Number(double value);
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
  // The three lines under each box, the worst of the last sample over the
  // elements drawn in it: the time it takes (a queue: how long a buffer waits
  // in it), what is thrown away there, and the age. owners: element -> its box;
  // one not there is its own box.
  std::map<std::string, std::vector<std::string>> Notes(
      const std::map<std::string, std::string>& owners) const;

 private:
  double last_elapsed_ms_ = 0;
  std::vector<Row> rows_;
  std::vector<std::string> order_;
  std::map<std::string, std::deque<Point>> kept_;
};

// What the lines of Notes mean, for someone who does not know the words.
std::string NotesHelp();

}  // namespace gps::doc

#endif  // GPS_DOC_TREND_TREND_H_
