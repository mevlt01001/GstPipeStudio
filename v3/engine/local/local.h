// local.h – the engine in this process: validates a Plan on GStreamer here, and runs one on a thread of its own.
// Secret (C45): the run and validation loops: threads, how often they look at the bus, how many log lines they hold.
// gst_init must have been called. Step 2's engine.supervisor puts this same engine in a child process.
#pragma once

#include "engine/api/api.h"

namespace gps::engine {

class LocalEngine : public Engine {
public:
    Report validate(const model::Plan& plan, const ValidateOptions& options, const CancelToken& cancel) override;
    RunHandle run(const model::Plan& plan, const model::ParamValues& values, const RunOptions& options,
                  std::shared_ptr<RunObserver> observer) override;
};

}  // namespace gps::engine
