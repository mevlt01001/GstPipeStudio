// trend.h – a run's samples, kept for the window to show.
// Secret (C58): what is kept of a run (the last kKept samples of each
// element), how a rate is made of counts, what a box shows of the elements
// drawn in it (their worst), and how a measured number is written.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_DOC_TREND_TREND_H_
#define GPS_V3_DOC_TREND_TREND_H_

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
  kPending,
  kDrop,
  kAge,
  kQueue,
  kInputRate,
  kOutputRate
};
inline constexpr std::size_t kMetricCount = 7;
std::array<Metric, kMetricCount> AllMetrics();
std::string_view NameOf(Metric metric);  // "Processing (ms)"
// "1.2"; "—" when it is unknown (negative).
std::string Number(double value);

// One element's numbers in one sample; a negative one is unknown.
struct Point {
  std::array<double, kMetricCount> values{-1, -1, -1, -1, -1, -1, -1};
  double of(Metric metric) const {
    return values[static_cast<std::size_t>(metric)];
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
  std::vector<double> Series(const std::string& element, Metric metric) const;
  // The lines under each box: the worst processing, drop and age of the last
  // sample over the elements drawn in it. owners: element -> its box; one not
  // there is its own box.
  std::map<std::string, std::vector<std::string>> Notes(
      const std::map<std::string, std::string>& owners) const;

 private:
  double last_elapsed_ms_ = 0;
  std::vector<Row> rows_;
  std::vector<std::string> order_;
  std::map<std::string, std::deque<Point>> kept_;
};

}  // namespace gps::doc

#endif  // GPS_V3_DOC_TREND_TREND_H_
