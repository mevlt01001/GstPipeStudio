// silence.h – names the element a check waited for in vain.
// Secret: how it is found from what came through each pad, and what to ask
// about each kind of source that says nothing.
// SPDX-License-Identifier: MIT
#ifndef GPS_ENGINE_SILENCE_SILENCE_H_
#define GPS_ENGINE_SILENCE_SILENCE_H_

#include <cstdint>
#include <string>
#include <vector>

#include "gst/pipeline/pipeline.h"
#include "model/catalog/catalog.h"
#include "model/plan/plan.h"

namespace gps::engine {

struct Silence {
  std::string element;  // the first one with the stream; "": none stands out
  std::string message;  // "Nothing came from rtspsrc_1 in 10 s. Is …?"
};

// pads: read with Options::meter, after waiting waited_ms for the first
// buffers. factories: those this computer has.
Silence SilenceOf(const model::Plan& plan,
                  const std::vector<gst::PadState>& pads,
                  const std::vector<model::FactoryEntry>& factories,
                  std::int64_t waited_ms);

}  // namespace gps::engine

#endif  // GPS_ENGINE_SILENCE_SILENCE_H_
