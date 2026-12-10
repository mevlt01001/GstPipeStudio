// meter.h – the raw counts of what flowed through one plan element between two readings.
// Secret (C49): their representation. gst.pipeline counts them; engine.metrics makes numbers people read of them.
#pragma once

#include <cstdint>
#include <string>

namespace gps::model {

struct MeterReading {
    std::string element;
    std::uint64_t in = 0, out = 0;                         // buffers through its sink pads, its src pads
    std::uint64_t cycles = 0;                              // an input followed by an output
    std::int64_t processingTotalUs = 0;                    // of those cycles
    std::uint64_t ageCount = 0;                            // outgoing buffers whose age is known
    std::int64_t ageTotalUs = 0;
    std::uint64_t qosProcessed = 0, qosDropped = 0;        // buffers its QoS messages told about
    double pendingMs = -1;                                 // an input waiting for its output now; negative: none
    double queueMs = -1;                                   // what a queue holds now; negative: not a queue
};

}  // namespace gps::model
