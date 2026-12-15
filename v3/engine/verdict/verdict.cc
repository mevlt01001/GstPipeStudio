// verdict.cc – see verdict.h. v2 gstreamer/session.cpp run().
// SPDX-License-Identifier: MIT
#include "engine/verdict/verdict.h"

#include "engine/policy/policy.h"

namespace gps::engine {

using End = RunResult::End;

std::string missingText(const model::SrcPadKey& pad) {
  return "the plan needs pad " + model::displayName(pad) +
         ", but the element never created it";
}

namespace {

RunResult missing(const model::SrcPadKey& pad) {
  return {End::Error, missingText(pad), pad.element, 0};
}

}  // namespace

std::optional<RunResult> problemOf(const gst::Snapshot& s, bool started) {
  if (s.failure)
    return RunResult{End::Error, s.failure->message, s.failure->element, 0};
  const auto end =
      policy::verdict(!s.missingPads.empty(), !s.freeSrcPads.empty());
  if (!end) return std::nullopt;
  if (*end == End::Error) return missing(s.missingPads.front());
  const model::SrcPadKey& pad = s.freeSrcPads.front();
  for (const gst::LinkRefusal& r : s.refusedLinks) {
    if (r.src == pad)
      return RunResult{End::Refused,
                       "link " + model::displayName(r.src) + " -> " +
                           model::displayName(r.sink) +
                           " was refused: " + r.reason,
                       pad.element, 0};
  }
  return RunResult{
      End::Refused,
      started
          ? "a src pad appeared while running and the plan does not link it: " +
                model::displayName(pad)
          : "the plan is not complete, src pad " + model::displayName(pad) +
                " has no link",
      pad.element, 0};
}

std::optional<RunResult> endOf(const gst::BusEvent& event,
                               const gst::Snapshot& s) {
  if (event.kind == gst::BusEvent::Kind::Eos)
    return RunResult{End::Eos, "", "", 0};
  if (event.kind != gst::BusEvent::Kind::Error) return std::nullopt;
  if (!s.missingPads.empty())
    return missing(
        s.missingPads
            .front());  // a pad that never came usually ends in not-linked
  return RunResult{End::Error, event.message, event.element, 0};
}

}  // namespace gps::engine
