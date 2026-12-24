// trend_test.cc – rates out of counts, the kept samples, unknown numbers, a
// box's worst, and how numbers are written.
// SPDX-License-Identifier: MIT
#include "doc/trend/trend.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <string_view>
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

  std::puts("-- notes: a box's worst; a template's box says Max");
  t.Clear();
  GPS_CHECK(t.empty() && t.rows().empty());
  ElementMetrics x = Of("x", 1.25, 0), y = Of("y", 3, 0), k = Of("k", -1, 0);
  x.drop_rate_percent = 5;
  t.Add(MetricsSample{250, {x, y, k}});
  const auto notes = t.Notes({{"x", "cam#1"}, {"y", "cam#1"}});
  GPS_CHECK_EQ(notes.size(), 2U);
  GPS_CHECK((notes.at("cam#1") ==
             std::vector<std::string>{"Max processing  3 ms",
                                      "Max dropped  5 %", "Max latency  —"}));
  GPS_CHECK_EQ(notes.at("k")[0], "Processing  —");

  std::puts("-- a queue: how long a buffer waits, and what it threw away");
  ElementMetrics q = Of("q", -1, 30), late = Of("late", 12, 10);
  q.waiting_ms = 80;
  q.queue_ms = 100;
  q.lost_buffers = 5;
  late.age_ms = 40;
  t.Clear();
  t.Add(MetricsSample{250, {q, late}});
  GPS_CHECK_EQ(t.rows()[0].point.of(Metric::kLost), 20.0);  // each second
  GPS_CHECK_EQ(t.rows()[0].point.of(Metric::kWaiting), 80.0);
  GPS_CHECK_EQ(t.rows()[1].point.of(Metric::kLost), -1.0);  // no queue
  auto lines = t.Notes({});
  GPS_CHECK(
      (lines.at("q") == std::vector<std::string>{"Waiting  80 ms",
                                                 "Lost  20 /s", "Latency  —"}));
  GPS_CHECK((lines.at("late") == std::vector<std::string>{"Processing  12 ms",
                                                          "Dropped  —",
                                                          "Latency  40 ms"}));
  // Both drawn in one box: the slow one's time, and what was lost.
  lines = t.Notes({{"q", "cam#1"}, {"late", "cam#1"}});
  GPS_CHECK(
      (lines.at("cam#1") == std::vector<std::string>{"Max processing  12 ms",
                                                     "Max lost  20 /s",
                                                     "Max latency  40 ms"}));
  late.drop_rate_percent = 25;
  q.lost_buffers = 0;
  t.Add(MetricsSample{500, {q, late}});
  lines = t.Notes({});
  GPS_CHECK_EQ(lines.at("q")[1], "Lost  0 /s");
  lines = t.Notes({{"q", "cam#1"}, {"late", "cam#1"}});
  GPS_CHECK_EQ(lines.at("cam#1")[1], "Max dropped  25 %");
  for (const char* word : {"Processing: ", "Waiting: ", "Dropped: ", "Lost: ",
                           "Latency: ", "— means it was not measured"}) {
    GPS_CHECK(gps::testing::Contains(gps::doc::NotesHelp(), word));
  }

  std::puts("-- a number to be read: the mean of what the last second knew");
  t.Clear();
  double now = 0;
  for (const double ms : {90.0, 10.0, -1.0, 20.0, 30.0}) {
    t.Add(MetricsSample{now += 250, {Of("x", ms, 0)}});
  }
  GPS_CHECK_EQ(t.Lately("x", Metric::kProcessing), 20.0);
  GPS_CHECK_EQ(t.Lately("x", Metric::kAge), -1.0);
  GPS_CHECK_EQ(t.Lately("nobody", Metric::kProcessing), -1.0);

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
  GPS_CHECK_EQ(Number(std::numeric_limits<double>::infinity()), "—");
  GPS_CHECK_EQ(ScaleTop(std::numeric_limits<double>::infinity()), 1.0);
  std::puts(
      "-- every number has a place, a column, a chart's title and a sense");
  GPS_CHECK(gps::doc::ChartMetrics().front() == Metric::kOutputRate);
  std::set<std::string_view> names, titles;
  for (std::size_t i = 0; i < gps::doc::kMetricCount; ++i) {
    const Metric m = gps::doc::AllMetrics()[i];
    GPS_CHECK_EQ(static_cast<std::size_t>(m),
                 i);  // a column's place is its own
    names.insert(gps::doc::NameOf(m));
    titles.insert(gps::doc::TitleOf(m));
    // The column's unit is the chart's.
    GPS_CHECK(gps::testing::Contains(std::string(gps::doc::NameOf(m)),
                                     std::string(gps::doc::UnitOf(m)) + ")"));
    GPS_CHECK(gps::doc::WhatOf(m).size() > 40);
  }
  GPS_CHECK_EQ(names.size(), gps::doc::kMetricCount);
  GPS_CHECK_EQ(titles.size(), gps::doc::kMetricCount);
  GPS_CHECK_EQ(gps::doc::NameOf(Metric::kInputRate), "Input (buffers/s)");
  return gps::testing::Finish("trend_test");
}
