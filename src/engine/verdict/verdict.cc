// verdict.cc – see verdict.h.
// SPDX-License-Identifier: MIT
#include "engine/verdict/verdict.h"

#include <optional>
#include <string>

#include "engine/api/api.h"
#include "engine/policy/policy.h"
#include "gst/pipeline/pipeline.h"
#include "model/padkey/padkey.h"

namespace gps::engine {

using End = RunResult::End;

std::string MissingText(const model::SrcPadKey& pad) {
  return model::SpokenName(pad) +
         " never came, and a link needs it. What comes into " + pad.element +
         " may not hold it.";
}

namespace {

RunResult Missing(const model::SrcPadKey& pad) {
  return {End::kError, MissingText(pad), pad.element, 0};
}

}  // namespace

std::optional<RunResult> ProblemOf(const gst::Snapshot& s, bool started) {
  if (s.failure) {
    return RunResult{End::kError, s.failure->message, s.failure->element, 0};
  }
  const auto end =
      policy::Verdict(!s.missing_pads.empty(), !s.free_src_pads.empty());
  if (!end) return std::nullopt;
  if (*end == End::kError) return Missing(s.missing_pads.front());
  const model::SrcPadKey& pad = s.free_src_pads.front();
  for (const gst::LinkRefusal& r : s.refused_links) {
    if (r.src == pad && r.further_on) {
      return RunResult{End::kRefused, r.further_on->message,
                       r.further_on->src.element, 0};
    }
    if (r.src == pad) {
      return RunResult{End::kRefused,
                       "link " + model::SpokenName(r.src) + " -> " +
                           model::DisplayName(r.sink) +
                           " was refused: " + r.reason,
                       pad.element, 0};
    }
  }
  return RunResult{
      End::kRefused,
      started ? "an output came while it ran and has no link: " +
                    model::SpokenName(pad) + ". Link it, or put fakesink there."
              : model::SpokenName(pad) +
                    " has no link. Link it, or put fakesink there.",
      pad.element, 0};
}

std::optional<RunResult> EndOf(const gst::BusEvent& event,
                               const gst::Snapshot& s) {
  if (event.kind == gst::BusEvent::Kind::kEos) {
    return RunResult{End::kEos, "", "", 0};
  }
  if (event.kind != gst::BusEvent::Kind::kError) return std::nullopt;
  if (!s.missing_pads.empty()) {
    return Missing(
        s.missing_pads
            .front());  // a pad that never came usually ends in not-linked
  }
  if (const auto& d = event.disagreement) {
    return RunResult{End::kError, d->message, d->src.element, 0};
  }
  return RunResult{End::kError, event.message, event.element, 0};
}

}  // namespace gps::engine
