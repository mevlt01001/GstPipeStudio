// policy.cpp – see policy.h.
#include "engine/policy/policy.h"

#include <cstdlib>
#include <set>

namespace gps::engine::policy {

bool timeoutInRange(long ms) { return ms >= 1 && ms <= kMaxTimeoutMs; }

std::variant<long, std::string> timeoutFromText(const std::string& text) {
    char* end = nullptr;
    const long ms = std::strtol(text.c_str(), &end, 10);
    if (text.empty() || *end != '\0' || !timeoutInRange(ms))
        return "--timeout-ms: '" + text + "' is not valid, use a whole number from 1 to " + std::to_string(kMaxTimeoutMs);
    return ms;
}

std::optional<std::string> checkProbe(long ms) {
    if (ms >= 0 && ms <= kMaxProbeMs) return std::nullopt;
    return "probe time must be 0–" + std::to_string(kMaxProbeMs) + " ms";
}

std::variant<long, std::string> probeFromText(const std::string& text) {
    char* end = nullptr;
    const long ms = std::strtol(text.c_str(), &end, 10);
    if (text.empty() || *end != '\0' || checkProbe(ms)) return "--probe-ms must be 0–" + std::to_string(kMaxProbeMs);
    return ms;
}

std::optional<RunResult::End> verdict(bool padMissing, bool padFree) {
    if (padMissing) return RunResult::End::Error;
    if (padFree) return RunResult::End::Refused;
    return std::nullopt;
}

Settled settled(const Settling& s) {
    if (s.unknownAtMs && s.elapsedMs - *s.unknownAtMs > kUnknownGraceMs && s.endsHaveCaps) return Settled::UnknownDataGrace;
    if (!s.live || s.refused) return Settled::No;
    if (s.elapsedMs >= kLiveCapsGraceMs && s.allLinkedPadsHaveCaps) return Settled::LiveCaps;
    if (s.elapsedMs >= kLiveIdleGraceMs && s.allPlannedLinksConnected && !s.fanout) return Settled::LiveIdle;
    return Settled::No;
}

bool unqueuedMultiSinkFanout(const model::Plan& plan) {
    auto linksFrom = [&](const std::string& element) {
        std::vector<const model::Plan::Link*> out;
        for (const model::Plan::Link& l : plan.links) {
            if (l.src.element == element) out.push_back(&l);
        }
        return out;
    };
    for (const model::Plan::Element& e : plan.elements) {
        const auto out = linksFrom(e.name);
        if (out.size() < 2) continue;
        int unqueuedSinks = 0;
        for (const model::Plan::Link* first : out) {  // does this branch reach a sink without passing a queue?
            std::vector<std::string> todo{first->sink.element};
            std::set<std::string> seen;
            bool reaches = false;
            while (!todo.empty() && !reaches) {
                const std::string current = todo.back();
                todo.pop_back();
                if (!seen.insert(current).second) continue;
                const model::Plan::Element* node = plan.find(current);
                if (!node || node->factory == "queue") continue;
                const auto next = linksFrom(current);
                reaches = next.empty();
                for (const model::Plan::Link* l : next) todo.push_back(l->sink.element);
            }
            if (reaches) ++unqueuedSinks;
        }
        if (unqueuedSinks >= 2) return true;
    }
    return false;
}

bool complete(const Report& r) {
    if (r.status != Report::Status::Ok || r.pads.empty() || !r.missing.empty() || !r.refused.empty()) return false;
    for (const PadReport& p : r.pads) {
        if (p.isSrc && (p.temporaryEnd || p.unknownData)) return false;
    }
    return true;
}

}  // namespace gps::engine::policy
