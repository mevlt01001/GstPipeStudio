// local.cpp – see local.h. The loops are v2 gstreamer/session.cpp update() and run(), the numbers in engine.policy.
#include "engine/local/local.h"

#include <atomic>
#include <chrono>
#include <deque>
#include <functional>
#include <future>
#include <mutex>

#include "engine/metrics/metrics.h"
#include "engine/policy/policy.h"
#include "gst/parse/parse.h"
#include "gst/pipeline/pipeline.h"
#include "gst/registry/registry.h"
#include "gst/value/caps.h"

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
    template <class Fn>
    void drain(const Fn& log) {
        std::deque<std::string> lines;
        size_t dropped = 0;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            lines.swap(lines_);
            std::swap(dropped, dropped_);
        }
        if (dropped) log("(" + std::to_string(dropped) + " log lines dropped)");
        for (const std::string& l : lines) log(l);
    }
    void drainTo(RunObserver& observer) { drain([&](const std::string& l) { observer.log(l); }); }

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
        ended_ = std::async(std::launch::async, [this] { return work(); });
    }
    ~LocalRun() override {
        stop();
        wait();
    }
    void stop() override { stopRequested_ = true; }
    bool waitFor(long ms) override { return ended_.wait_for(std::chrono::milliseconds(ms)) == std::future_status::ready; }
    RunResult wait() override { return ended_.get(); }

private:
    RunResult work() {
        const Clock::time_point begin = Clock::now();
        RunResult result = execute(begin);
        result.ms = since(begin);
        lines_.drainTo(*observer_);
        observer_->finished(result);
        return result;
    }

    RunResult execute(Clock::time_point begin) {
        if (auto e = model::check(plan_)) return {End::Error, e->message, "", 0};
        if (auto e = model::checkValues(plan_, values_)) return {End::Error, e->message, "", 0};
        gst::Options gopts;
        gopts.paramValues = values_;
        gopts.meter = options_.measure;
        auto created = gst::LivePipeline::create(plan_, gopts, [this](const std::string& l) { lines_.push(l); });
        if (created.error) return {End::Error, created.error->message, created.error->element, 0};
        gst::LivePipeline& pipe = *created.pipeline;
        if (auto problem = problemOf(pipe.snapshot(), false)) return *problem;

        RunResult result;
        Clock::time_point lastSample = begin;
        auto sample = [&] {
            lastSample = Clock::now();
            lines_.drainTo(*observer_);
            observer_->sample(metrics::sampleOf(pipe.readMeter(), since(begin)));
        };
        pipe.play();
        std::optional<End> stopping;  // Interrupted or Timeout once EOS has been sent
        Clock::time_point stopSince;
        for (bool done = false; !done;) {
            lines_.drainTo(*observer_);
            if (options_.measure && since(lastSample) >= metrics::kSampleEveryMs) sample();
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
        if (options_.measure) sample();  // what the last interval held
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
    std::shared_future<RunResult> ended_;
};

// ---- validation

PadReport reportOf(const gst::PadState& p) {
    PadReport r;
    r.element = p.element;
    r.pad = p.pad;
    r.identity = p.identity;
    r.templateName = p.templateName;
    r.presence = p.presence;
    r.isSrc = p.isSrc;
    r.linked = p.linked;
    r.temporaryEnd = p.temporaryEnd;
    r.unknownData = p.unknownData;
    r.caps = p.caps;
    r.allowed = p.allowed;
    r.allowedStructures = p.allowedStructures;
    return r;
}

std::string refusalText(const gst::LinkRefusal& r) {
    return model::displayName(r.src) + " -> " + model::displayName(r.sink) + ": " + r.reason;
}

void setProblem(Report& r, Report::Status status, const std::string& message, const std::string& element = "") {
    r.status = status;
    r.message = message;
    r.errorElement = element;
}

const char* settledText(policy::Settled s) {
    switch (s) {
        case policy::Settled::UnknownDataGrace: return "no ASYNC_DONE expected: an end sees unknown data, the other ends are ready";
        case policy::Settled::LiveCaps: return "live pipeline: all links and caps negotiated; waiting for live input";
        case policy::Settled::LiveIdle: return "live pipeline: links ready, waiting for live input";
        case policy::Settled::No: break;
    }
    return "";
}

// The loop: start, then look until the plan settled, failed, timed out or was cancelled.
void settle(gst::LivePipeline& pipe, const model::Plan& plan, long timeoutMs, const CancelToken& cancel, Clock::time_point begin,
            LineQueue& lines, const std::function<void(const std::string&)>& say, Report& r) {
    using Status = Report::Status;
    pipe.start();
    const bool fanout = policy::unqueuedMultiSinkFanout(plan);
    std::optional<double> unknownAt;
    for (bool settled = false; !settled;) {
        lines.drain(say);
        if (since(begin) > timeoutMs) {
            r.status = Status::Timeout;
            r.message = "timed out: no buffer arrived within " + std::to_string(timeoutMs) + " ms";
            return;
        }
        if (cancel.cancelled()) {
            r.status = Status::Error;
            r.message = "stopped before the pipeline settled, because the tool was asked to stop";
            return;
        }
        const gst::Snapshot snap = pipe.snapshot();
        if (snap.failure) {
            setProblem(r, Status::Error, snap.failure->message, snap.failure->element);
            return;
        }
        if (!snap.missingPads.empty()) {
            r.status = Status::PadMissing;
            return;
        }
        const gst::Readiness ready = pipe.readiness();
        const policy::Settled why = policy::settled({since(begin), pipe.isLive(), unknownAt, ready.endsHaveCaps,
                                                     ready.allLinkedPadsHaveCaps, ready.allPlannedLinksConnected,
                                                     !snap.refusedLinks.empty(), fanout});
        if (why != policy::Settled::No) {
            if (say) say(settledText(why));
            return;
        }
        const auto event = pipe.pollBus(kBusPollMs);
        if (!event) continue;
        switch (event->kind) {
            case gst::BusEvent::Kind::AsyncDone:
            case gst::BusEvent::Kind::Eos: settled = true; break;
            case gst::BusEvent::Kind::UnknownData: unknownAt = since(begin); break;
            case gst::BusEvent::Kind::Error: setProblem(r, Status::Error, event->text, event->element); return;
            case gst::BusEvent::Kind::Warning: break;
        }
    }
}

}  // namespace

Report LocalEngine::validate(const model::Plan& plan, const ValidateOptions& options, const CancelToken& cancel) {
    using Status = Report::Status;
    const Clock::time_point begin = Clock::now();
    const long timeoutMs = options.timeoutMs > 0 ? options.timeoutMs : policy::kDefaultValidateTimeoutMs;
    LineQueue lines;  // GStreamer's threads speak too; the caller hears every line on its own thread
    auto say = [&](const std::string& l) { if (options.log) options.log(l); };
    Report r;
    if (auto e = model::check(plan)) {
        setProblem(r, Status::Error, e->message);
    } else {
        gst::Options gopts;
        gopts.freePads = gst::FreePadMode::TemporaryEnd;
        auto created = gst::LivePipeline::create(plan, gopts, [&](const std::string& l) { lines.push(l); });
        if (created.error) {
            setProblem(r, Status::Error, created.error->message, created.error->element);
        } else {
            gst::LivePipeline& pipe = *created.pipeline;
            settle(pipe, plan, timeoutMs, cancel, begin, lines, say, r);
            if (r.status == Status::Ok) {
                pipe.checkMissing();
                if (!pipe.snapshot().missingPads.empty()) r.status = Status::PadMissing;
            }
            const gst::Snapshot snap = pipe.snapshot();
            r.missing = snap.missingPads;
            for (const gst::LinkRefusal& f : snap.refusedLinks) {
                r.refused.push_back({f.src, f.sink, f.reason});
                r.diagnostics.push_back(f.atSink ? Diagnostic{f.sink.element, f.sink.name, refusalText(f), true}
                                                 : Diagnostic{f.src.element, model::padText(f.src), refusalText(f), true});
            }
            for (const model::SrcPadKey& m : snap.missingPads)
                r.diagnostics.push_back({m.element, model::padText(m), model::displayName(m), false});
            if (r.status == Status::PadMissing) {
                r.message = missingText(r.missing.front());
                r.errorElement.clear();
            }
            // A refused link often starves a sink, and a sink without input never prerolls.
            if (r.status == Status::Timeout && !snap.refusedLinks.empty()) r.message += "; refused link: " + refusalText(snap.refusedLinks.front());
            for (const gst::PadState& p : pipe.pads()) r.pads.push_back(reportOf(p));  // before NULL: pads and caps go with it
            pipe.stop();
        }
    }
    lines.drain(say);
    if (r.status != Status::Ok && !r.errorElement.empty()) r.diagnostics.insert(r.diagnostics.begin(), {r.errorElement, {}, r.message, true});
    r.complete = policy::complete(r);
    r.ms = since(begin);
    return r;
}

model::VersionInfo LocalEngine::version() { return gst::version(); }
std::vector<model::FactoryEntry> LocalEngine::factories() { return gst::factories(); }
std::variant<model::FactoryInfo, std::string> LocalEngine::factory(const std::string& name) { return gst::factory(name); }
std::variant<std::vector<std::string>, std::string> LocalEngine::compatible(const std::string& caps) { return gst::compatible(caps); }
std::variant<model::ParsedCaps, std::string> LocalEngine::caps(const std::string& text) { return gst::parseCaps(text); }
std::variant<std::vector<model::FactoryEntry>, std::string> LocalEngine::pluginFile(const std::string& path) { return gst::pluginFile(path); }
void LocalEngine::refresh() { gst::refresh(); }

RunHandle LocalEngine::run(const model::Plan& plan, const model::ParamValues& values, const RunOptions& options,
                           std::shared_ptr<RunObserver> observer) {
    return RunHandle(std::make_unique<LocalRun>(plan, values, options, std::move(observer)));
}

std::variant<model::Imported, std::string> LocalEngine::import(const std::string& launchText, long probeMs) {
    if (auto why = policy::checkProbe(probeMs)) return *why;
    auto imported = gst::parseLaunch(launchText, probeMs);
    if (const auto* it = std::get_if<model::Imported>(&imported)) {
        if (auto e = model::check(it->plan)) return e->message;
    }
    return imported;
}

}  // namespace gps::engine
