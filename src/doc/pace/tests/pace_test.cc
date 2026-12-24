// pace_test.cc – what each box of a running pipeline shows.
// SPDX-License-Identifier: MIT
#include "doc/pace/pace.h"

#include <cstdint>
#include <cstdio>
#include <string>

#include "doc/trend/trend.h"
#include "engine/api/api.h"
#include "testing/check.h"

using gps::doc::Pace;
using gps::doc::PacesOf;
using gps::doc::Trend;
using gps::engine::ElementMetrics;
using gps::engine::MetricsSample;

namespace {

ElementMetrics Of(const std::string& name, double works, std::uint64_t in,
                  std::uint64_t out) {
  ElementMetrics m;
  m.element = name;
  m.processing_ms = works;
  m.input_buffers = in;
  m.output_buffers = out;
  return m;
}

}  // namespace

int main() {
  Trend t;
  ElementMetrics queue = Of("queue", 190, 10, 10);
  queue.waiting_ms = 210;
  t.Add(MetricsSample{
      500,
      {Of("cam", -1, 0, 10), Of("scale", 30, 10, 10), queue, Of("x", 1, 10, 10),
       Of("y", 45, 10, 10), Of("screen", -1, 10, 0)}});
  const auto paces = PacesOf(t, {{"x", "part#1"}, {"y", "part#1"}});
  GPS_CHECK_EQ(paces.size(), 5U);

  std::puts("-- its work, its pictures a second, its share of the time");
  GPS_CHECK_EQ(paces.at("scale").works, "30 ms");
  GPS_CHECK_EQ(paces.at("scale").rate, "20 /s");
  GPS_CHECK(paces.at("scale").share > 0.59 && paces.at("scale").share < 0.61);

  std::puts("-- not known, and not said: a source's and a sink's work");
  GPS_CHECK((paces.at("cam") == Pace{"–", "20 /s", -1}));
  GPS_CHECK((paces.at("screen") == Pace{"–", "20 /s", -1}));

  std::puts("-- a queue does not work: its pictures wait");
  GPS_CHECK((paces.at("queue") == Pace{"waits 210 ms", "20 /s", -1}));

  std::puts("-- a template's box tells of its busiest; never more than all");
  GPS_CHECK_EQ(paces.at("part#1").works, "45 ms");
  t.Add(MetricsSample{1000, {Of("scale", 90, 10, 10)}});
  GPS_CHECK_EQ(PacesOf(t, {}).at("scale").share, 1.0);

  std::puts("-- the mean of the last second: it can be read");
  GPS_CHECK_EQ(PacesOf(t, {}).at("scale").works, "60 ms");
  t.Add(MetricsSample{2000, {Of("scale", 10, 20, 20)}});
  GPS_CHECK_EQ(PacesOf(t, {}).at("scale").works, "10 ms");
  return gps::testing::Finish("pace_test");
}
