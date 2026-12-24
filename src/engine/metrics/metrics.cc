// metrics.cc – see metrics.h.
// SPDX-License-Identifier: MIT
#include "engine/metrics/metrics.h"

#include <cstdint>
#include <vector>

#include "engine/api/api.h"
#include "model/meter/meter.h"

namespace gps::engine::metrics {
namespace {

constexpr double kUnknown = -1;

double MeanMs(std::int64_t total_us, std::uint64_t count) {
  return count ? total_us / 1000.0 / count : kUnknown;
}

}  // namespace

MetricsSample SampleOf(const std::vector<model::MeterReading>& readings,
                       double elapsed_ms) {
  MetricsSample sample;
  sample.elapsed_ms = elapsed_ms;
  for (const model::MeterReading& r : readings) {
    ElementMetrics& m = sample.elements.emplace_back();
    m.element = r.element;
    m.age_ms = MeanMs(r.age_total_us, r.age_count);
    m.queue_ms = r.queue_ms;
    m.queue_full = r.queue_full;
    m.processing_ms = MeanMs(r.processing_total_us, r.cycles);
    m.pending_ms = r.pending_ms;
    m.waiting_ms = MeanMs(r.waited_total_us, r.waited_count);
    m.processing_cycles = r.cycles;
    const double told = static_cast<double>(r.qos_processed) + r.qos_dropped;
    m.drop_rate_percent = told > 0 ? 100.0 * r.qos_dropped / told : kUnknown;
    m.qos_processed = r.qos_processed;
    m.qos_dropped = r.qos_dropped;
    m.lost_buffers = r.lost;
    m.input_buffers = r.in;
    m.output_buffers = r.out;
    m.in_thread = r.in_thread;
    m.out_thread = r.out_thread;
  }
  return sample;
}

}  // namespace gps::engine::metrics
