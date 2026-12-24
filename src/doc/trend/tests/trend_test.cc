// trend_test.cc – rates out of counts, the kept samples, unknown numbers, a
// box's worst, and how numbers are written.
// SPDX-License-Identifier: MIT
#include "doc/trend/trend.h"

#include <cstdint>
#include <cstdio>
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
  GPS_CHECK((t.Series("a", Metric::kProcessing) ==
             std::vector<Trend::Timed>{{500, 2}, {750, 4}}));
  GPS_CHECK(t.Series("none", Metric::kProcessing).empty());
  t.Add(MetricsSample{750, {Of("a", 1, 5)}});  // no time: no rate
  GPS_CHECK_EQ(t.rows()[0].point.of(Metric::kOutputRate), -1.0);

  std::puts("-- only the last kKept samples are kept");
  for (int i = 0; i < 200; ++i) {
    t.Add(MetricsSample{1000.0 + i, {Of("a", i, 1)}});
  }
  const std::vector<Trend::Timed> kept = t.Series("a", Metric::kProcessing);
  GPS_CHECK(kept.size() == Trend::kKept && kept.back().value == 199);
  GPS_CHECK_EQ(kept.back().ms, 1199.0);

  t.Clear();
  GPS_CHECK(t.empty() && t.rows().empty());

  std::puts("-- nothing comes into a source: no number, not zero");
  t.Without("cam", Metric::kInputRate);
  t.Add(MetricsSample{500, {Of("cam", 2, 0), Of("a", 2, 0)}});
  GPS_CHECK_EQ(t.rows()[0].point.of(Metric::kInputRate), -1.0);
  GPS_CHECK_EQ(t.rows()[1].point.of(Metric::kInputRate), 0.0);
  t.Clear();

  std::puts("-- numbers and names");
  using gps::doc::Number;
  using gps::doc::ScaleTop;
  GPS_CHECK_EQ(Number(1.25), "1.25");
  GPS_CHECK_EQ(Number(27.94), "27.9");
  GPS_CHECK_EQ(Number(0.0423), "0.042");  // was "0.0": three figures now
  GPS_CHECK_EQ(Number(1250.4), "1250");
  GPS_CHECK_EQ(Number(3), "3");
  GPS_CHECK_EQ(Number(0), "0");
  GPS_CHECK_EQ(Number(0.0002), "<0.001");
  GPS_CHECK_EQ(Number(-1), "—");
  std::puts("-- a chart's scale: 1, 2, 2.5, 5 of a power of ten");
  GPS_CHECK_EQ(ScaleTop(0.042), 0.05);
  GPS_CHECK_EQ(ScaleTop(31), 50.0);
  GPS_CHECK_EQ(ScaleTop(2.2), 2.5);
  GPS_CHECK_EQ(ScaleTop(100), 100.0);
  GPS_CHECK_EQ(ScaleTop(0), 1.0);
  GPS_CHECK_EQ(ScaleTop(-1), 1.0);
  for (Metric m : gps::doc::AllMetrics()) {
    GPS_CHECK(!gps::doc::WhatOf(m).empty() && !gps::doc::TitleOf(m).empty());
  }
  GPS_CHECK_EQ(gps::doc::Said(Metric::kProcessing, 6.12), "6.12 ms");
  GPS_CHECK_EQ(gps::doc::Said(Metric::kInputRate, 25), "25 /s");
  GPS_CHECK_EQ(gps::doc::Said(Metric::kAge, -1), "");
  GPS_CHECK_EQ(gps::doc::AllMetrics().size(), gps::doc::kMetricCount);
  return gps::testing::Finish("trend_test");
}
