// policy.cpp – see policy.h.
#include "engine/policy/policy.h"

namespace gps::engine::policy {

bool timeoutInRange(long ms) { return ms >= 1 && ms <= kMaxTimeoutMs; }

std::optional<RunResult::End> verdict(bool padMissing, bool padFree) {
    if (padMissing) return RunResult::End::Error;
    if (padFree) return RunResult::End::Refused;
    return std::nullopt;
}

}  // namespace gps::engine::policy
