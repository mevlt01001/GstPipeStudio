// gst_engine.h – the native execution backend: validates or runs an ExecutionPlan in this process with GStreamer (gps-update).
#pragma once
#include "session.h"
#include "pipeline.h"
#include <atomic>

namespace gps {
// Native backend: owns the run, never borrows the editable document. execute()
// completes on the calling thread. The GUI uses the process adapter instead.
class GstEngine final : public IExecutionBackend {
public:
    explicit GstEngine(UpdateOptions options = {}, LogFn log = {}) : options_(std::move(options)), log_(std::move(log)) {}
    void execute(const ExecutionPlan&, Completion) override;
    void cancel() override { cancelled_ = true; }
private:
    UpdateOptions options_;
    LogFn log_;
    std::atomic<bool> cancelled_{false};
};
} // namespace gps
