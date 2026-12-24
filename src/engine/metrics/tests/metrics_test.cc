// metrics_test.cc – every number of a sample, known and unknown.
// SPDX-License-Identifier: MIT
#include "engine/metrics/metrics.h"

#include "model/meter/meter.h"
#include "testing/check.h"

namespace engine = gps::engine;
namespace model = gps::model;

int main() {
  model::MeterReading busy;
  busy.element = "a";
  busy.in = 4, busy.out = 3;
  busy.cycles = 2, busy.processing_total_us = 5000;
  busy.age_count = 4, busy.age_total_us = 10000;
  busy.qos_processed = 8, busy.qos_dropped = 2;
  busy.pending_ms = 7, busy.queue_ms = 0;
  busy.waited_count = 2, busy.waited_total_us = 9000, busy.lost = 0;
  model::MeterReading idle;
  idle.element = "b";

  const auto s = engine::metrics::SampleOf({busy, idle}, 250);
  GPS_CHECK(s.elapsed_ms == 250 && s.elements.size() == 2);
  const auto& a = s.elements[0];
  GPS_CHECK(a.element == "a" && a.input_buffers == 4 && a.output_buffers == 3 &&
            a.processing_cycles == 2);
  GPS_CHECK_EQ(a.processing_ms, 2.5);
  GPS_CHECK_EQ(a.age_ms, 2.5);
  GPS_CHECK_EQ(a.drop_rate_percent, 20.0);
  GPS_CHECK(a.qos_processed == 8 && a.qos_dropped == 2 && a.pending_ms == 7 &&
            a.queue_ms == 0);

  GPS_CHECK_EQ(a.waiting_ms, 4.5);
  GPS_CHECK(a.lost_buffers == 0);

  const auto& b = s.elements[1];  // nothing came: unknown, not 0 and not NaN
  GPS_CHECK_EQ(b.processing_ms, -1.0);
  GPS_CHECK_EQ(b.age_ms, -1.0);
  GPS_CHECK_EQ(b.drop_rate_percent, -1.0);
  GPS_CHECK(b.pending_ms == -1 && b.queue_ms == -1);
  GPS_CHECK(b.waiting_ms == -1 && b.lost_buffers == -1);

  GPS_CHECK(engine::metrics::SampleOf({}, 1).elements.empty());
  return gps::testing::Finish("metrics_test");
}
