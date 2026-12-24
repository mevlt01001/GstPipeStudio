// metrics.h – what a run's samples say, and how often they come.
// Secret: the definition of every measured number. No GStreamer: gst.pipeline
// counts, this makes numbers of it.
// SPDX-License-Identifier: MIT
#ifndef GPS_ENGINE_METRICS_METRICS_H_
#define GPS_ENGINE_METRICS_METRICS_H_

#include <cstdint>
#include <vector>

#include "engine/api/api.h"
#include "model/meter/meter.h"

namespace gps::engine::metrics {

constexpr std::int64_t kSampleEveryMs = 250;

// One sample out of the counts since the sample before.
MetricsSample SampleOf(const std::vector<model::MeterReading>& readings,
                       double elapsed_ms);

}  // namespace gps::engine::metrics

#endif  // GPS_ENGINE_METRICS_METRICS_H_
