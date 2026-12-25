// desk.cc – see desk.h.
// SPDX-License-Identifier: MIT
#include "ai/tools/desk.h"

#include <chrono>
#include <functional>
#include <optional>
#include <string>
#include <thread>
#include <variant>

#include "ai/bridge/bridge.h"
#include "doc/conffile/conffile.h"
#include "doc/session/session.h"
#include "os/clock/clock.h"

namespace gps::ai {
namespace {

constexpr double kBusyMs = 10'000;  // the window reads an element, saves…
constexpr std::chrono::milliseconds kPause{50};

const char* const kElsewhere =
    "you work on another document now: %. Call get_pipeline_state to see it, "
    "then do this again";

bool IsEmpty(const doc::Session& session) {
  return session.graph().elements().empty() &&
         session.graph().templates().empty();
}

std::string Elsewhere(const std::string& which) {
  std::string text = kElsewhere;
  return text.replace(text.find('%'), 1, which);
}

}  // namespace

std::optional<Answered> Desk::Say(Ask ask) const {
  if (!window_) return std::nullopt;
  ask.who = client_;
  return window_->Say(ask);
}

std::optional<std::string> Desk::Know(const Answered& answered) {
  if (const auto* no = std::get_if<Refusal>(&answered)) return no->why;
  live_ = std::get<Front>(answered);
  return session_.Mirror(live_->path, live_->text, live_->modified);
}

std::optional<std::string> Desk::Take(Use use) {
  if (!live_ && !IsEmpty(session_)) had_own_ = true;
  const bool own_work = !live_ && session_.modified() && !IsEmpty(session_);
  if (own_work) return std::nullopt;
  if (const auto front = Say({Ask::What::kFront, ""})) {
    if (auto why = Know(*front)) {
      return use == Use::kNothing ? std::nullopt : why;
    }
  } else if (live_) {
    live_.reset();
    session_.New();  // the window kept its own
  }
  const bool new_here = known_.empty() && (IsEmpty(session_) ||
                                           (use == Use::kChecks && !had_own_));
  if ((use == Use::kWorks || use == Use::kChecks) && known_ != here() &&
      !new_here) {
    if (!live_) {
      return Elsewhere(
          "the studio's window was closed, and its document with it (what was "
          "not saved comes back with the window); this one is new and empty");
    }
    return Elsewhere("the one in front of the user in the studio's window, " +
                     (live_->path.empty() ? "in no file yet" : live_->path));
  }
  if (use != Use::kNothing) known_ = here();
  return std::nullopt;
}

Desk::Given Desk::Give(const std::function<bool()>& stop) {
  if (!live_) return Given::kDone;
  const os::Moment began = os::Now();
  for (;;) {
    const auto answered = Say({Ask::What::kPut, "", live_->id, live_->at,
                               doc::WriteConf(session_.graph())});
    if (!answered) {
      why_ = "the studio's window was closed meanwhile";
      return Given::kNo;
    }
    const auto* no = std::get_if<Refusal>(&*answered);
    if (no == nullptr) {
      const auto why = Know(*answered);
      why_ = why.value_or("");
      return why ? Given::kNo : Given::kDone;
    }
    why_ = no->why;
    if (no->kind == Refusal::Kind::kChanged) return Given::kAgain;
    if (no->kind == Refusal::Kind::kNo || stop() ||
        os::MsSince(began) > kBusyMs) {
      return Given::kNo;
    }
    std::this_thread::sleep_for(kPause);
  }
}

std::optional<std::string> Desk::Open(const std::string& path) {
  // The mirror tries it first: the window is not asked for what cannot be.
  session_.New();
  if (auto why = session_.Open(path)) return why;
  const auto answered =
      Say({.what = Ask::What::kOpen, .who = "", .path = session_.path()});
  if (!answered) return "the studio's window was closed meanwhile";
  if (auto why = Know(*answered)) return why;
  known_ = here();
  return std::nullopt;
}

std::optional<std::string> Desk::Save(const std::string& path, bool overwrite) {
  const auto answered = Say({.what = Ask::What::kSave,
                             .who = "",
                             .id = live_->id,
                             .at = live_->at,
                             .path = path,
                             .overwrite = overwrite});
  if (!answered) return "the studio's window was closed meanwhile";
  return Know(*answered);
}

void Desk::Reread() { Say({Ask::What::kReread, ""}); }

}  // namespace gps::ai
