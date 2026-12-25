// api.h – what every engine offers, wherever it runs (in this process or in a
// child process). A contract module: it hides no secret, it is the face
// engine.local and engine.supervisor implement. Catalog answers the registry's
// questions, Runner works on pipelines.
// SPDX-License-Identifier: MIT
#ifndef GPS_ENGINE_API_API_H_
#define GPS_ENGINE_API_API_H_

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "model/caps/caps.h"
#include "model/catalog/catalog.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "os/packages/packages.h"

namespace gps::engine {

struct RunOptions {
  std::int64_t timeout_ms = 0;  // 0 = none; engine.policy gives the range
  bool measure = false;  // the observer hears samples too, and a run in which
                         // something never came says so; false: nothing is
                         // measured, at no cost
};

struct RunResult {
  enum class End { kEos, kInterrupted, kTimeout, kError, kRefused };
  End end = End::kError;  // Refused: a src pad without a link, or a link
                          // GStreamer refused
  // "" for Eos; otherwise the first problem, as its owner worded it. One that
  // was stopped has it when it is measured and something never came.
  std::string message;
  std::string element;  // the plan element the problem belongs to, "" when none
  double ms = 0;        // how long the run took
  std::vector<os::Absent> absent{};  // what the plan needs and is not installed
};

// What is said of a run that did not end when it should have.
inline RunResult Hangs() {
  return {RunResult::End::kError,
          "it did not end when it was asked to: an element hangs",
          "",
          0,
          {}};
}

// What went through one plan element since the sample before; a negative number
// is unknown.
struct ElementMetrics {
  std::string element;
  // With a live source: how long ago an outgoing picture arrived here, the
  // mean. It grows with everything that held the picture on the way: queues,
  // slow elements, and a sink that waits for the clock when no queue is
  // between. What the camera and the network took before is not in it.
  double age_ms = -1;
  double queue_ms = -1;    // the time a queue holds now
  double queue_full = -1;  // that, of what the queue may hold: 0 to 1
  double processing_ms =
      -1;  // from an input to the next output, the mean of the finished cycles;
           // unknown for a queue, which does no work
  double pending_ms = -1;  // how long an input has waited for an output
  double waiting_ms = -1;  // queues: how long what came out was in it, the mean
  std::uint64_t processing_cycles = 0;
  double drop_rate_percent = -1;  // of the buffers QoS messages told about
  std::uint64_t qos_processed = 0, qos_dropped = 0;
  std::int64_t lost_buffers = -1;  // queues: thrown away here, because the
                                   // queue was full (leaky)
  std::uint64_t input_buffers = 0, output_buffers = 0;
  // The threads that bring its buffers in and take them out, a number for each.
  // Elements with the same number take turns; 0: not known.
  int in_thread = 0, out_thread = 0;
};
// What the stream waits for, in the sentence a check says it in.
struct Silence {
  std::string element;  // the first one with the stream; "": none stands out
  std::string message;  // "Nothing came from rtspsrc_1 in 10 s. Is …?"
  std::vector<model::SrcPadKey> queues{};  // the outputs that lack one
  bool operator==(const Silence&) const = default;
};
struct MetricsSample {
  double elapsed_ms = 0;                 // since the run began
  std::vector<ElementMetrics> elements;  // plan order
  // What has given nothing since the run began, once that is long enough to be
  // told; its message is empty while there is none.
  Silence silence{};
};

// Hears a run. Called on the engine's own thread, never at the same time from
// two threads; must not block or throw.
class RunObserver {
 public:
  RunObserver() = default;
  RunObserver(const RunObserver&) = delete;
  RunObserver& operator=(const RunObserver&) = delete;
  virtual ~RunObserver() = default;
  virtual void Log(const std::string& line) = 0;
  virtual void Sample(const MetricsSample&) {
  }  // with RunOptions::measure; the last one comes before finished
  // The result is known, the pipeline still has to come down: an element that
  // hangs may never let it, and Finished() is not called then.
  virtual void Ending(const RunResult&) {}
  virtual void Finished(const RunResult& result) = 0;
};

// What an engine keeps per run; the engine implements it, users hold a
// RunHandle.
class RunControl {
 public:
  RunControl() = default;
  RunControl(const RunControl&) = delete;
  RunControl& operator=(const RunControl&) = delete;
  virtual ~RunControl() = default;
  virtual void Stop() = 0;  // ask the run to end; it ends as Interrupted
  virtual bool WaitFor(std::int64_t ms) = 0;  // true when the run has ended,
                                              // waiting at most ms for it
  virtual RunResult Wait() = 0;               // blocks until the run has ended
};

// One run. Move-only; destroying it stops the run and waits for it.
class RunHandle {
 public:
  explicit RunHandle(std::unique_ptr<RunControl> control)
      : control_(std::move(control)) {}
  RunHandle(RunHandle&&) noexcept = default;
  RunHandle& operator=(RunHandle&&) noexcept = default;
  RunHandle(const RunHandle&) = delete;
  RunHandle& operator=(const RunHandle&) = delete;
  ~RunHandle() {
    if (control_) {
      control_->Stop();
      control_->Wait();
    }
  }
  // What it writes is finished first. Asked again, it is cut off where it is.
  void Stop() { control_->Stop(); }
  RunResult Wait() { return control_->Wait(); }
  // Waits, and stops the run the first time should_stop() is true; it is asked
  // every poll_ms (engine.policy).
  RunResult WaitUntil(const std::function<bool()>& should_stop,
                      std::int64_t poll_ms) {
    for (bool asked = false; !control_->WaitFor(poll_ms);) {
      if (asked || !should_stop()) continue;
      control_->Stop();
      asked = true;
    }
    return control_->Wait();
  }

 private:
  std::unique_ptr<RunControl> control_;
};

// ---- validation: the plan played once with a temporary end on every free src
// pad, every pad and its caps reported.

struct Report;

struct ValidateOptions {
  std::int64_t timeout_ms = 0;  // for all of it; 0: engine.policy's limits, one
                                // for the start and one for the first buffers
  std::function<void(const std::string&)>
      log;  // called on the validating thread; may be empty
  std::function<void(const Report&)>
      found{};  // the answer, on the same thread, before the pipeline comes
                // down: an element that hangs may never let it. May be empty
};

// Asked from another thread (or, with `also`, from a signal flag); a validation
// or an import that sees it ends at once.
class CancelToken {
 public:
  explicit CancelToken(std::function<bool()> also = {})
      : also_(std::move(also)) {}
  void Cancel() { asked_ = true; }
  bool cancelled() const { return asked_ || (also_ && also_()); }

 private:
  std::atomic<bool> asked_{false};
  std::function<bool()> also_;
};
constexpr char kCancelled[] = "cancelled";  // what an import says then

struct PadReport {
  std::string element, pad, identity,
      template_name;  // identity: SrcPadKey text, or the sink's name (its
                      // template if Request)
  model::PadPresence presence = model::PadPresence::kAlways;
  bool is_src = false, linked = false, temporary_end = false,
       unknown_data = false;
  // It came by itself beside an output that is linked, and no link names it: a
  // camera's sound. The pipeline plays without it.
  bool spare = false;
  std::string caps,
      allowed;  // what flowed (a free pad: at its end), what it could carry
  std::vector<model::CapsStructure> allowed_structures;
};

struct LinkRefusal {
  model::SrcPadKey src;
  model::SinkPadKey sink;
  std::string reason;
};

struct Diagnostic {
  std::string element, pad, message;
  bool is_error = true;
  // Where two formats did not meet, at the link of this src pad: the installed
  // factories that make them, put between; the usual one first.
  std::vector<std::string> between{};
  // It is the caps written on the link that ask: what is put there goes before
  // them.
  bool before_caps = false;
};

struct Report {
  enum class Status { kOk, kError, kTimeout, kPadMissing };
  Status status = Status::kOk;
  std::string message, error_element;
  double ms = 0;
  std::vector<PadReport> pads;
  std::vector<model::SrcPadKey>
      missing;  // planned src pads GStreamer never made
  std::vector<LinkRefusal> refused;
  std::vector<os::Absent> absent;  // what the plan needs and is not installed
  std::vector<Diagnostic> diagnostics;
  // No element of it is a source: what it works on comes from outside. Its
  // status is kOk when that is all, and its message says which pads are free.
  bool part = false;
  bool complete = false;  // engine.policy::complete(): nothing left open, the
                          // plan could run as it is
};

class Runner {
 public:
  Runner() = default;
  Runner(const Runner&) = delete;
  Runner& operator=(const Runner&) = delete;
  virtual ~Runner() = default;
  // Blocks until the plan settled, failed, timed out or was cancelled; never
  // throws.
  virtual Report Validate(const model::Plan& plan,
                          const ValidateOptions& options,
                          const CancelToken& cancel) = 0;
  virtual RunHandle Run(const model::Plan& plan,
                        const model::ParamValues& values,
                        const RunOptions& options,
                        std::shared_ptr<RunObserver> observer) = 0;
  // A gst-launch description as a plan that model::check accepts; the string
  // says why it is none. probe_ms > 0 plays it for that long (engine.policy
  // gives the range), so that links of pads that come while playing are found.
  // An element may take minutes to start then, or hang: cancel ends it.
  virtual std::variant<model::Imported, std::string> Import(
      const std::string& launch_text, std::int64_t probe_ms,
      const CancelToken& cancel) = 0;
};

// ---- the registry's questions. Every answer that can fail carries why as a
// string.

class Catalog {
 public:
  Catalog() = default;
  Catalog(const Catalog&) = delete;
  Catalog& operator=(const Catalog&) = delete;
  virtual ~Catalog() = default;
  virtual model::VersionInfo Version() = 0;
  virtual std::vector<model::FactoryEntry> Factories() = 0;  // sorted by name
  virtual std::variant<model::FactoryInfo, std::string> Factory(
      const std::string& name) = 0;
  // Factories whose sink accepts the caps, best rank first; "" = every factory
  // with a sink template.
  virtual std::variant<std::vector<std::string>, std::string> Compatible(
      const std::string& caps) = 0;
  virtual std::variant<model::ParsedCaps, std::string> Caps(
      const std::string& text) = 0;
  // The factories a plugin file registers, loaded where it cannot harm
  // (engine.supervisor: a fresh process).
  virtual std::variant<std::vector<model::FactoryEntry>, std::string>
  PluginFile(const std::string& path) = 0;
  virtual void Refresh() = 0;  // plugins changed on disk: the answers and the
                               // plans from now on know them
};

class Engine : public Catalog, public Runner {};

}  // namespace gps::engine

#endif  // GPS_ENGINE_API_API_H_
