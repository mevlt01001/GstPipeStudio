// policy.h – how long things may take, when a validation has seen enough, and
// what a run that met a problem ends as.
// Secret: the numbers and the verdicts. No GStreamer; every waiting time of a
// run or validation lives here only.
// SPDX-License-Identifier: MIT
#ifndef GPS_ENGINE_POLICY_POLICY_H_
#define GPS_ENGINE_POLICY_POLICY_H_

#include <cstdint>
#include <optional>
#include <string>
#include <variant>

#include "engine/api/api.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"

namespace gps::engine::policy {

// A run asked to stop finishes what it writes: a recording without its end
// cannot be opened.
constexpr std::int64_t kEosWaitMs =
    2500;  // it is cut off once nothing has moved towards a file for this
           // long, or its sources go on
constexpr std::int64_t kFinishMostMs = 120'000;  // and after this at the latest
constexpr std::int64_t kFinishSayMs = 1000;  // it says so often that it goes on
constexpr std::int64_t kStopForceKillMs =
    7000;  // a program asked to stop that says nothing for this long ends even
           // if GStreamer hangs: kEosWaitMs, then what a heavy pipeline takes
           // to come down
constexpr std::int64_t kSilentStartMs =
    300;  // an element that would not start has this long to say why
constexpr std::int64_t kStopPollMs =
    20;  // how often a program looks whether it was asked to stop
constexpr std::int64_t kMaxTimeoutMs = 86'400'000;
constexpr std::int64_t kMaxProbeMs =
    10'000;  // how long an import may play what it imports
constexpr std::int64_t kImportUnplayedMs =
    30'000;  // and how long one may take that plays nothing
constexpr std::int64_t kStudioProbeMs =
    1000;  // the studio's imports (the window, MCP) play this long, to find
           // the pads that come later; gps-import's own default is 0
static_assert(kStopForceKillMs > kEosWaitMs,
              "the forced end must leave EOS its time");

constexpr std::int64_t kTellSilenceMs =
    5000;  // a run in which something gives nothing for so long says so

// A run time limit a user may give: 1 ms to one day.
bool TimeoutInRange(std::int64_t ms);
// Whether a run asked to stop stopped_ms ago is let go on: something moved
// towards a file arrived_ms ago, and its sources have ended.
bool MayFinish(double stopped_ms, double arrived_ms, bool sources_ended);
// The --timeout-ms text read as such a limit, or why it is not one.
std::variant<std::int64_t, std::string> TimeoutFromText(
    const std::string& text);

// How long an import may play: 0 (not at all) to kMaxProbeMs; why not, or
// nullopt.
std::optional<std::string> CheckProbe(std::int64_t ms);
// The longest an import that plays for probe_ms may take: its elements have as
// long to start as a validation's.
std::int64_t ImportLimitMs(std::int64_t probe_ms);
// The --probe-ms text read as such a time, or why it is not one.
std::variant<std::int64_t, std::string> ProbeFromText(const std::string& text);

// What a run that met these ends as, nullopt while it met none. A planned pad
// that never came is the cause of what follows it (a not-linked error, a free
// pad), so it wins; a run has no temporary ends, so a free src pad refuses it.
std::optional<RunResult::End> Verdict(bool pad_missing, bool pad_free);

// What is said of a pipeline without an element.
inline constexpr const char* kNothingYet =
    "There is nothing to play yet: add an element to begin.";

// ---- validation

constexpr std::int64_t kDefaultValidateTimeoutMs =
    10'000;  // for the first buffers, once every element has started
constexpr std::int64_t kValidateStartLimitMs =
    600'000;  // for the elements to start: one that loads a model makes its
              // engine first, and the first time that takes minutes
constexpr std::int64_t kUnknownGraceMs =
    500;  // a dead end (unknown data) never prerolls; the others get this long
          // after it
constexpr std::int64_t kRefusedGraceMs =
    1000;  // what a refused link should have carried never comes; the other
           // branches get this long without a step forward
constexpr std::int64_t kLiveCapsGraceMs =
    400;  // a live pipeline with all caps negotiated is done after this
constexpr std::int64_t kLiveIdleGraceMs =
    3000;  // a live pipeline, all links made, in which nothing new was
           // negotiated for this long waits for input: it is done

// The longest a validation asked for with this timeout may take, its elements'
// start included. A timeout the caller chose (> 0) is for all of it; without
// one the start has its own limit.
std::int64_t ValidateLimitMs(std::int64_t timeout_ms);

// How long after its elements have started a validation gives up, when their
// start took started_ms.
std::int64_t WaitAfterStartMs(std::int64_t timeout_ms, double started_ms);

// What the validation loop knows at one look; everything is measured from when
// the elements had started: loading a model says nothing about the input.
struct Settling {
  double elapsed_ms = 0;
  double progress_ms = 0;  // when something was negotiated last
  bool live = false;       // no preroll: ASYNC_DONE will not come
  std::optional<double>
      unknown_at_ms;  // when the last temporary end met unknown data
  bool ends_have_caps = false, all_linked_pads_have_caps = false,
       all_planned_links_connected = false;
  bool refused = false;  // a link was refused
  bool part = false;     // no element is a source: nothing will ever come
  bool fanout = false;   // UnqueuedBranches(plan) names some
};

enum class Settled { kNo, kPart, kUnknownDataGrace, kLiveCaps, kLiveIdle };

// Whether the validation has seen enough without ASYNC_DONE or EOS, and why.
// Pad problems are decided before.
Settled settled(const Settling& s);

// The outputs of the first element that feeds two or more sinks without a queue
// on the way, those without one; none: there is no such element. GStreamer
// cannot preroll that (tee ! sink, sink). "queue" is core plumbing, named like
// the temporary end's elements.
std::vector<model::SrcPadKey> UnqueuedBranches(const model::Plan& plan);

// The plan could run as it is: validated ok, pads reported, nothing missing or
// refused, no src pad left open but a spare one, and a source in it.
bool Complete(const Report& report);

}  // namespace gps::engine::policy

#endif  // GPS_ENGINE_POLICY_POLICY_H_
