// verdict.h – what a live pipeline's state means as a run's result.
// Secret (C54): which of the things gst.pipeline reports ends a run, as what,
// and in which words. A run in this process (engine.local) and a packaged
// pipeline (ship.module) both ask here, so they end the same way.
#pragma once

#include <optional>
#include <string>

#include "engine/api/api.h"
#include "gst/pipeline/pipeline.h"
#include "model/padkey/padkey.h"

namespace gps::engine {

// The problem a snapshot holds, if any: a pad handler's failure, a missing pad,
// a free pad. started: it plays already.
std::optional<RunResult> problemOf(const gst::Snapshot& snapshot, bool started);
// What a bus event ends the run as: EOS, or an error with its cause; nullopt:
// the run goes on.
std::optional<RunResult> endOf(const gst::BusEvent& event,
                               const gst::Snapshot& snapshot);

std::string missingText(
    const model::SrcPadKey& pad);  // "the plan needs pad e.p, but ..."

}  // namespace gps::engine
