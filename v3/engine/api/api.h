// api.h – what every engine offers, wherever it runs (in this process or in a child process).
// A contract module: it hides no secret, it is the face engine.local (and in step 2d engine.supervisor) implement.
// Runner (validate, run) since step 2a; Catalog joins in 2b, import in step 3 (docs/v3/step2-isolation-validation.md §1).
#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <variant>
#include <vector>

#include "model/caps/caps.h"
#include "model/catalog/catalog.h"
#include "model/padkey/padkey.h"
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

// ---- validation: the plan played once with a temporary end on every free src pad, every pad and its caps reported.

struct ValidateOptions {
    long timeoutMs = 0;                            // 0: engine.policy's default
    std::function<void(const std::string&)> log;   // called on the validating thread; may be empty
};

// Asked from another thread (or, with `also`, from a signal flag); a validation that sees it ends at once.
class CancelToken {
public:
    explicit CancelToken(std::function<bool()> also = {}) : also_(std::move(also)) {}
    void cancel() { asked_ = true; }
    bool cancelled() const { return asked_ || (also_ && also_()); }

private:
    std::atomic<bool> asked_{false};
    std::function<bool()> also_;
};

struct PadReport {
    std::string element, pad, identity, templateName;  // identity: SrcPadKey text, or the sink's name (its template if Request)
    model::PadPresence presence = model::PadPresence::Always;
    bool isSrc = false, linked = false, temporaryEnd = false, unknownData = false;
    std::string caps, allowed;                          // what flowed (a free pad: at its end), what it could carry
    std::vector<model::CapsStructure> allowedStructures;
};

struct LinkRefusal {
    model::SrcPadKey src;
    model::SinkPadKey sink;
    std::string reason;
};

struct Diagnostic {
    std::string element, pad, message;
    bool isError = true;
};

struct Report {
    enum class Status { Ok, Error, Timeout, PadMissing };
    Status status = Status::Ok;
    std::string message, errorElement;
    double ms = 0;
    std::vector<PadReport> pads;
    std::vector<model::SrcPadKey> missing;  // planned src pads GStreamer never made
    std::vector<LinkRefusal> refused;
    std::vector<Diagnostic> diagnostics;
    bool complete = false;  // engine.policy::complete(): nothing left open, the plan could run as it is
};

class Runner {
public:
    virtual ~Runner() = default;
    // Blocks until the plan settled, failed, timed out or was cancelled; never throws.
    virtual Report validate(const model::Plan& plan, const ValidateOptions& options, const CancelToken& cancel) = 0;
    virtual RunHandle run(const model::Plan& plan, const model::ParamValues& values, const RunOptions& options,
                          std::shared_ptr<RunObserver> observer) = 0;
};

// ---- the registry's questions. Every answer that can fail carries why as a string.

class Catalog {
public:
    virtual ~Catalog() = default;
    virtual model::VersionInfo version() = 0;
    virtual std::vector<model::FactoryEntry> factories() = 0;  // sorted by name
    virtual std::variant<model::FactoryInfo, std::string> factory(const std::string& name) = 0;
    // Factories whose sink accepts the caps, best rank first; "" = every factory with a sink template.
    virtual std::variant<std::vector<std::string>, std::string> compatible(const std::string& caps) = 0;
    virtual std::variant<model::ParsedCaps, std::string> caps(const std::string& text) = 0;
    // The factories a plugin file registers, loaded where it cannot harm (engine.supervisor: a fresh process).
    virtual std::variant<std::vector<model::FactoryEntry>, std::string> pluginFile(const std::string& path) = 0;
};

class Engine : public Catalog, public Runner {};

}  // namespace gps::engine
