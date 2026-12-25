// policy.cc – see policy.h.
// SPDX-License-Identifier: MIT
#include "engine/policy/policy.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <set>
#include <string>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"

namespace gps::engine::policy {

bool TimeoutInRange(std::int64_t ms) { return ms >= 1 && ms <= kMaxTimeoutMs; }

bool MayFinish(double stopped_ms, double arrived_ms, bool sources_ended) {
  return stopped_ms <= kFinishMostMs && arrived_ms <= kEosWaitMs &&
         (sources_ended || stopped_ms <= kEosWaitMs);
}

std::variant<std::int64_t, std::string> TimeoutFromText(
    const std::string& text) {
  char* end = nullptr;
  const std::int64_t ms = std::strtol(text.c_str(), &end, 10);
  if (text.empty() || *end != '\0' || !TimeoutInRange(ms)) {
    return "--timeout-ms: '" + text +
           "' is not valid, use a whole number from 1 to " +
           std::to_string(kMaxTimeoutMs);
  }
  return ms;
}

std::optional<std::string> CheckProbe(std::int64_t ms) {
  if (ms >= 0 && ms <= kMaxProbeMs) return std::nullopt;
  return "probe time must be 0–" + std::to_string(kMaxProbeMs) + " ms";
}

std::variant<std::int64_t, std::string> ProbeFromText(const std::string& text) {
  char* end = nullptr;
  const std::int64_t ms = std::strtol(text.c_str(), &end, 10);
  if (text.empty() || *end != '\0' || CheckProbe(ms)) {
    return "--probe-ms must be 0–" + std::to_string(kMaxProbeMs);
  }
  return ms;
}

std::optional<RunResult::End> Verdict(bool pad_missing, bool pad_free) {
  if (pad_missing) return RunResult::End::kError;
  if (pad_free) return RunResult::End::kRefused;
  return std::nullopt;
}

std::int64_t ImportLimitMs(std::int64_t probe_ms) {
  return probe_ms > 0 ? kValidateStartLimitMs + probe_ms : kImportUnplayedMs;
}

std::int64_t ValidateLimitMs(std::int64_t timeout_ms) {
  return timeout_ms > 0 ? timeout_ms
                        : kValidateStartLimitMs + kDefaultValidateTimeoutMs;
}

std::int64_t WaitAfterStartMs(std::int64_t timeout_ms, double started_ms) {
  if (timeout_ms <= 0) return kDefaultValidateTimeoutMs;
  return std::max<std::int64_t>(
      0, timeout_ms - static_cast<std::int64_t>(started_ms));
}

Settled settled(const Settling& s) {
  if (s.part && !s.refused) return Settled::kPart;
  if (s.unknown_at_ms && s.elapsed_ms - *s.unknown_at_ms > kUnknownGraceMs &&
      s.ends_have_caps) {
    return Settled::kUnknownDataGrace;
  }
  if (!s.live || s.refused) return Settled::kNo;
  if (s.elapsed_ms >= kLiveCapsGraceMs && s.all_linked_pads_have_caps) {
    return Settled::kLiveCaps;
  }
  if (s.elapsed_ms - s.progress_ms >= kLiveIdleGraceMs &&
      s.all_planned_links_connected && !s.fanout) {
    return Settled::kLiveIdle;
  }
  return Settled::kNo;
}

std::vector<model::SrcPadKey> UnqueuedBranches(const model::Plan& plan) {
  auto links_from = [&](const std::string& element) {
    std::vector<const model::Plan::Link*> out;
    for (const model::Plan::Link& l : plan.links) {
      if (l.src.element == element) out.push_back(&l);
    }
    return out;
  };
  for (const model::Plan::Element& e : plan.elements) {
    const auto out = links_from(e.name);
    if (out.size() < 2) continue;
    std::vector<model::SrcPadKey> unqueued;
    for (const model::Plan::Link* first :
         out) {  // does this branch reach a sink without passing a queue?
      std::vector<std::string> todo{first->sink.element};
      std::set<std::string> seen;
      bool reaches = false;
      while (!todo.empty() && !reaches) {
        const std::string current = todo.back();
        todo.pop_back();
        if (!seen.insert(current).second) continue;
        const model::Plan::Element* node = plan.Find(current);
        if (!node || node->factory == "queue") continue;
        const auto next = links_from(current);
        reaches = next.empty();
        for (const model::Plan::Link* l : next) todo.push_back(l->sink.element);
      }
      if (reaches) unqueued.push_back(first->src);
    }
    if (unqueued.size() >= 2) return unqueued;
  }
  return {};
}

bool Complete(const Report& r) {
  if (r.status != Report::Status::kOk || r.part || r.pads.empty() ||
      !r.missing.empty() || !r.refused.empty()) {
    return false;
  }
  for (const PadReport& p : r.pads) {
    if (p.is_src && (p.temporary_end || p.unknown_data)) return false;
  }
  return true;
}

}  // namespace gps::engine::policy
