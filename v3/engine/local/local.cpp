// local.cpp – see local.h. The loop is v2 gstreamer/session.cpp run(), with the numbers moved to engine.policy.
#include "engine/local/local.h"

#include <atomic>
#include <chrono>
#include <deque>
#include <mutex>
#include <thread>

#include "engine/policy/policy.h"
#include "gst/pipeline/pipeline.h"

namespace gps::engine {
namespace {

using End = RunResult::End;
using Clock = std::chrono::steady_clock;

constexpr int kBusPollMs = 50;          // how long one look at the bus waits
constexpr size_t kMaxQueuedLines = 10000;  // log lines held for the observer; beyond that the oldest go

double since(Clock::time_point begin) { return std::chrono::duration<double, std::milli>(Clock::now() - begin).count(); }

// Lines may come from GStreamer's streaming threads; the observer hears them on the run's thread only.
class LineQueue {
public:
    void push(const std::string& line) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (lines_.size() >= kMaxQueuedLines) {
            lines_.pop_front();
            ++dropped_;
        }
        lines_.push_back(line);
    }
    void drainTo(RunObserver& observer) {
        std::deque<std::string> lines;
        size_t dropped = 0;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            lines.swap(lines_);
            std::swap(dropped, dropped_);
        }
        if (dropped) observer.log("(" + std::to_string(dropped) + " log lines dropped)");
        for (const std::string& l : lines) observer.log(l);
    }

private:
    std::mutex mutex_;
    std::deque<std::string> lines_;
    size_t dropped_ = 0;
};

std::string missingText(const model::SrcPadKey& pad) {
    return "the plan needs pad " + model::displayName(pad) + ", but the element never created it";
}

// The problem a snapshot holds, if any: a pad handler's failure, a missing pad, a free pad.
std::optional<RunResult> problemOf(const gst::Snapshot& s, bool started) {
    if (s.failure) return RunResult{End::Error, s.failure->message, s.failure->element, 0};
    const auto end = policy::verdict(!s.missingPads.empty(), !s.freeSrcPads.empty());
    if (!end) return std::nullopt;
    if (*end == End::Error) return RunResult{End::Error, missingText(s.missingPads.front()), s.missingPads.front().element, 0};
    const model::SrcPadKey& pad = s.freeSrcPads.front();
    for (const gst::LinkRefusal& r : s.refusedLinks) {
        if (r.src == pad)
            return RunResult{End::Refused, "link " + model::displayName(r.src) + " -> " + model::displayName(r.sink) + " was refused: " + r.reason, pad.element, 0};
    }
    return RunResult{End::Refused,
                     started ? "a src pad appeared while running and the plan does not link it: " + model::displayName(pad)
                             : "the plan is not complete, src pad " + model::displayName(pad) + " has no link",
                     pad.element, 0};
}

class LocalRun : public RunControl {
public:
    LocalRun(model::Plan plan, model::ParamValues values, RunOptions options, std::shared_ptr<RunObserver> observer)
        : plan_(std::move(plan)), values_(std::move(values)), options_(options), observer_(std::move(observer)) {
        thread_ = std::thread([this] { work(); });
    }
    ~LocalRun() override {
        stop();
        wait();
    }
    void stop() override { stopRequested_ = true; }
    RunResult wait() override {
        std::lock_guard<std::mutex> lock(joinMutex_);
        if (thread_.joinable()) thread_.join();
        return result_;
    }

private:
    void work() {
        const Clock::time_point begin = Clock::now();
        result_ = execute(begin);
        result_.ms = since(begin);
        lines_.drainTo(*observer_);
        observer_->finished(result_);
    }

    RunResult execute(Clock::time_point begin) {
        if (auto e = model::check(plan_)) return {End::Error, e->message, "", 0};
        if (auto e = model::checkValues(plan_, values_)) return {End::Error, e->message, "", 0};
        auto created = gst::LivePipeline::create(plan_, gst::Options{values_}, [this](const std::string& l) { lines_.push(l); });
        if (created.error) return {End::Error, created.error->message, created.error->element, 0};
        gst::LivePipeline& pipe = *created.pipeline;
        if (auto problem = problemOf(pipe.snapshot(), false)) return *problem;

        RunResult result;
        pipe.play();
        std::optional<End> stopping;  // Interrupted or Timeout once EOS has been sent
        Clock::time_point stopSince;
        for (bool done = false; !done;) {
            lines_.drainTo(*observer_);
            if (auto problem = problemOf(pipe.snapshot(), true)) {
                result = *problem;
                break;
            }
            if (!stopping) {
                std::optional<End> reason;
                if (stopRequested_) reason = End::Interrupted;
                else if (options_.timeoutMs > 0 && since(begin) > options_.timeoutMs) reason = End::Timeout;
                if (reason && !pipe.sendEos()) {  // nothing started yet: nothing to finish
                    result.end = *reason;
                    break;
                }
                if (reason) {
                    stopping = reason;
                    stopSince = Clock::now();
                }
            } else if (since(stopSince) > policy::kEosWaitMs) {  // the EOS never came back
                result.end = *stopping;
                break;
            }
            const auto event = pipe.pollBus(kBusPollMs);
            if (!event) continue;
            if (event->kind == gst::BusEvent::Kind::Eos) {
                result.end = stopping ? *stopping : End::Eos;
                done = true;
            } else if (event->kind == gst::BusEvent::Kind::Error) {
                const auto missing = pipe.snapshot().missingPads;  // a pad that never came usually ends in not-linked
                result = missing.empty() ? RunResult{End::Error, event->message, event->element, 0}
                                         : RunResult{End::Error, missingText(missing.front()), missing.front().element, 0};
                done = true;
            }
        }
        if (result.end == End::Eos || result.end == End::Interrupted || result.end == End::Timeout) {
            pipe.checkMissing();  // it may have ended before the loop looked
            if (auto problem = problemOf(pipe.snapshot(), true)) result = *problem;
        }
        pipe.stop();
        return result;
    }

    model::Plan plan_;
    model::ParamValues values_;
    RunOptions options_;
    std::shared_ptr<RunObserver> observer_;
    std::atomic<bool> stopRequested_{false};
    LineQueue lines_;
    RunResult result_;
    std::mutex joinMutex_;
    std::thread thread_;
};

}  // namespace

RunHandle LocalEngine::run(const model::Plan& plan, const model::ParamValues& values, const RunOptions& options,
                           std::shared_ptr<RunObserver> observer) {
    return RunHandle(std::make_unique<LocalRun>(plan, values, options, std::move(observer)));
}

}  // namespace gps::engine
