// trend_test.cc – rates out of counts, the kept samples, unknown numbers, a
// box's worst, and how numbers are written.
// SPDX-License-Identifier: MIT
#include "doc/trend/trend.h"

#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "engine/api/api.h"
#include "testing/check.h"

using gps::doc::Metric;
using gps::doc::Trend;
using gps::engine::ElementMetrics;
using gps::engine::MetricsSample;

namespace {

ElementMetrics Of(const std::string& name, double processing,
                  std::uint64_t in) {
  ElementMetrics m;
  m.element = name;
  m.processing_ms = processing;
  m.input_buffers = in;
  return m;
}

}  // namespace

int main() {
  std::puts("-- rates: counts over the time since the sample before");
  Trend t;
  GPS_CHECK(t.empty());
  t.Add(MetricsSample{500, {Of("a", 2, 10), Of("b", -1, 0)}});
  GPS_CHECK_EQ(t.rows().size(), 2U);
  GPS_CHECK_EQ(t.rows()[0].point.of(Metric::kInputRate), 20.0);  // since 0
  t.Add(MetricsSample{750, {Of("a", 4, 5)}});
  GPS_CHECK_EQ(t.rows().size(), 1U);
  GPS_CHECK_EQ(t.rows()[0].point.of(Metric::kInputRate), 20.0);
  GPS_CHECK((t.elements() == std::vector<std::string>{"a", "b"}));
  GPS_CHECK((t.Series("a", Metric::kProcessing) == std::vector<double>{2, 4}));
  GPS_CHECK(t.Series("none", Metric::kProcessing).empty());
  t.Add(MetricsSample{750, {Of("a", 1, 5)}});  // no time: no rate
  GPS_CHECK_EQ(t.rows()[0].point.of(Metric::kOutputRate), -1.0);

  std::puts("-- only the last kKept samples are kept");
  for (int i = 0; i < 200; ++i) {
    t.Add(MetricsSample{1000.0 + i, {Of("a", i, 1)}});
  }
  const std::vector<double> kept = t.Series("a", Metric::kProcessing);
  GPS_CHECK(kept.size() == Trend::kKept && kept.back() == 199);

  std::puts("-- notes: a box's worst; a template's box says Max");
  t.Clear();
  GPS_CHECK(t.empty() && t.rows().empty());
  ElementMetrics x = Of("x", 1.25, 0), y = Of("y", 3, 0), k = Of("k", -1, 0);
  x.drop_rate_percent = 5;
  t.Add(MetricsSample{250, {x, y, k}});
  const auto notes = t.Notes({{"x", "cam#1"}, {"y", "cam#1"}});
  GPS_CHECK_EQ(notes.size(), 2U);
  GPS_CHECK((notes.at("cam#1") ==
             std::vector<std::string>{"Max processing  3.0 ms",
                                      "Max drop  5.0 %", "Max age  —"}));
  GPS_CHECK_EQ(notes.at("k")[0], "Processing  —");

  std::puts("-- numbers and names");
  GPS_CHECK_EQ(gps::doc::Number(1.25), "1.2");
  GPS_CHECK_EQ(gps::doc::Number(-1), "—");
  GPS_CHECK_EQ(gps::doc::NameOf(Metric::kInputRate), "Input (buffers/s)");
  GPS_CHECK_EQ(gps::doc::AllMetrics().size(), gps::doc::kMetricCount);
  return gps::testing::Finish("trend_test");
}
