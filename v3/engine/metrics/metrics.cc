// metrics.cpp – see metrics.h.
#include "engine/metrics/metrics.h"

namespace gps::engine::metrics {
namespace {

constexpr double kUnknown = -1;

double meanMs(std::int64_t totalUs, std::uint64_t count) { return count ? totalUs / 1000.0 / count : kUnknown; }

}  // namespace

MetricsSample sampleOf(const std::vector<model::MeterReading>& readings, double elapsedMs) {
    MetricsSample sample;
    sample.elapsedMs = elapsedMs;
    for (const model::MeterReading& r : readings) {
        ElementMetrics& m = sample.elements.emplace_back();
        m.element = r.element;
        m.ageMs = meanMs(r.ageTotalUs, r.ageCount);
        m.queueMs = r.queueMs;
        m.processingMs = meanMs(r.processingTotalUs, r.cycles);
        m.pendingMs = r.pendingMs;
        m.processingCycles = r.cycles;
        const double told = static_cast<double>(r.qosProcessed) + r.qosDropped;
        m.dropRatePercent = told > 0 ? 100.0 * r.qosDropped / told : kUnknown;
        m.qosProcessed = r.qosProcessed;
        m.qosDropped = r.qosDropped;
        m.inputBuffers = r.in;
        m.outputBuffers = r.out;
    }
    return sample;
}

}  // namespace gps::engine::metrics
