// api.h – what every engine offers, wherever it runs (in this process or in a child process).
// A contract module: it hides no secret, it is the face engine.local (and in step 2 engine.supervisor) implement.
// Step 1 holds run(); factories, factory, compatible, pluginFile, validate and import arrive with their types in
// steps 2-3 (docs/v3/module-guide.md §5).
#pragma once

#include <memory>
#include <string>

#include "model/plan/plan.h"

namespace gps::engine {

struct RunOptions {
    long timeoutMs = 0;  // 0 = none; engine.policy gives the range
};

struct RunResult {
    enum class End { Eos, Interrupted, Timeout, Error, Refused };
    End end = End::Error;  // Refused: a src pad without a link, or a link GStreamer refused
    std::string message;   // "" for Eos; otherwise the first problem, as its owner worded it
    std::string element;   // the plan element the problem belongs to, "" when none
    double ms = 0;         // how long the run took
};

// Hears a run. Called on the engine's own thread, never at the same time from two threads; must not block or throw.
class RunObserver {
public:
    virtual ~RunObserver() = default;
    virtual void log(const std::string& line) = 0;
    virtual void finished(const RunResult& result) = 0;
};

// What an engine keeps per run; the engine implements it, users hold a RunHandle.
class RunControl {
public:
    virtual ~RunControl() = default;
    virtual void stop() = 0;          // ask the run to end; it ends as Interrupted
    virtual RunResult wait() = 0;     // blocks until the run has ended
};

// One run. Move-only; destroying it stops the run and waits for it.
class RunHandle {
public:
    explicit RunHandle(std::unique_ptr<RunControl> control) : control_(std::move(control)) {}
    RunHandle(RunHandle&&) noexcept = default;
    RunHandle& operator=(RunHandle&&) noexcept = default;
    ~RunHandle() {
        if (control_) {
            control_->stop();
            control_->wait();
        }
    }
    void stop() { control_->stop(); }
    RunResult wait() { return control_->wait(); }

private:
    std::unique_ptr<RunControl> control_;
};

class Engine {
public:
    virtual ~Engine() = default;
    virtual RunHandle run(const model::Plan& plan, const model::ParamValues& values, const RunOptions& options,
                          std::shared_ptr<RunObserver> observer) = 0;
};

}  // namespace gps::engine
