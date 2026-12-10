// metrics_test.cpp – every number of a sample, known and unknown.
#include "engine/metrics/metrics.h"
#include "testing/check.h"

using namespace gps;

int main() {
    model::MeterReading busy;
    busy.element = "a";
    busy.in = 4, busy.out = 3;
    busy.cycles = 2, busy.processingTotalUs = 5000;
    busy.ageCount = 4, busy.ageTotalUs = 10000;
    busy.qosProcessed = 8, busy.qosDropped = 2;
    busy.pendingMs = 7, busy.queueMs = 0;
    model::MeterReading idle;
    idle.element = "b";

    const auto s = engine::metrics::sampleOf({busy, idle}, 250);
    CHECK(s.elapsedMs == 250 && s.elements.size() == 2);
    const auto& a = s.elements[0];
    CHECK(a.element == "a" && a.inputBuffers == 4 && a.outputBuffers == 3 && a.processingCycles == 2);
    CHECK_EQ(a.processingMs, 2.5);
    CHECK_EQ(a.ageMs, 2.5);
    CHECK_EQ(a.dropRatePercent, 20.0);
    CHECK(a.qosProcessed == 8 && a.qosDropped == 2 && a.pendingMs == 7 && a.queueMs == 0);

    const auto& b = s.elements[1];  // nothing came: unknown, not 0 and not NaN
    CHECK_EQ(b.processingMs, -1.0);
    CHECK_EQ(b.ageMs, -1.0);
    CHECK_EQ(b.dropRatePercent, -1.0);
    CHECK(b.pendingMs == -1 && b.queueMs == -1);

    CHECK(engine::metrics::sampleOf({}, 1).elements.empty());
    return gps::testing::finish("metrics_test");
}
