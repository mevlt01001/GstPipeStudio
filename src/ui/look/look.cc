// look.cc – see look.h.
// SPDX-License-Identifier: MIT
#include "ui/look/look.h"

#include <optional>

#include "doc/standing/standing.h"
#include "model/kind/kind.h"
#include "qtui/icons.h"

namespace gps::ui {

using qtui::Icon;
using qtui::Ink;

Look LookOf(model::Kind kind) {
  using model::Kind;
  switch (kind) {
    case Kind::kSource:
      return {Icon::kSource, Ink::kAccent};
    case Kind::kSink:
      return {Icon::kSink, Ink::kSink};
    case Kind::kFilter:
      return {Icon::kFilter, Ink::kMuted};
    case Kind::kCodec:
      return {Icon::kCodec, Ink::kCodec};
    case Kind::kQueue:
      return {Icon::kQueue, Ink::kMuted};
    case Kind::kBranch:
      return {Icon::kBranch, Ink::kMuted};
    case Kind::kAi:
      return {Icon::kAi, Ink::kNvidia};
    case Kind::kSound:
      return {Icon::kSound, Ink::kMuted};
    case Kind::kOwn:
      return {Icon::kOwn, Ink::kAccent};
    case Kind::kTemplate:
      return {Icon::kTemplate, Ink::kAccent};
  }
  return {Icon::kFilter, Ink::kMuted};
}

std::optional<Look> LookOf(doc::Tone tone) {
  using doc::Tone;
  switch (tone) {
    case Tone::kQuiet:
      return std::nullopt;
    case Tone::kGood:
      return Look{Icon::kCheck, Ink::kLive};
    case Tone::kLive:
      return Look{Icon::kDot, Ink::kLive};
    case Tone::kWarning:
      return Look{Icon::kWarning, Ink::kWarning};
    case Tone::kError:
      return Look{Icon::kProblem, Ink::kError};
  }
  return std::nullopt;
}

}  // namespace gps::ui
