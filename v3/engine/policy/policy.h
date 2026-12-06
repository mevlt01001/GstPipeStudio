// policy.h – how long things may take and what a run that met a problem ends as.
// Secret (C18): the numbers and the verdicts. No GStreamer; every waiting time of a run lives here and only here.
#pragma once

#include <optional>

#include "engine/api/api.h"

namespace gps::engine::policy {

constexpr long kEosWaitMs = 1500;        // after a stop request EOS gets this long to come back (v2 session.cpp:10)
constexpr long kStopForceKillMs = 2000;  // a program asked to stop ends by then even if GStreamer hangs (> kEosWaitMs)
constexpr long kMaxTimeoutMs = 86'400'000;
static_assert(kStopForceKillMs > kEosWaitMs, "the forced end must leave EOS its time");

// A run time limit a user may give: 1 ms to one day.
bool timeoutInRange(long ms);

// What a run that met these ends as, nullopt while it met none. A planned pad that never came is the cause of what
// follows it (a not-linked error, a free pad), so it wins; a run has no temporary ends, so a free src pad refuses it.
std::optional<RunResult::End> verdict(bool padMissing, bool padFree);

}  // namespace gps::engine::policy
