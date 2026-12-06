// local.h – the engine in this process: runs a Plan on GStreamer here, on a thread of its own.
// Secret (C45): the run loop: its thread, how often it looks at the bus, how many log lines it holds for the observer.
// gst_init must have been called. Step 2's engine.supervisor puts this same engine in a child process.
#pragma once

#include "engine/api/api.h"

namespace gps::engine {

class LocalEngine : public Engine {
public:
    RunHandle run(const model::Plan& plan, const model::ParamValues& values, const RunOptions& options,
                  std::shared_ptr<RunObserver> observer) override;
};

}  // namespace gps::engine
