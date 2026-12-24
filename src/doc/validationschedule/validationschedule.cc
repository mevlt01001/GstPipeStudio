// validationschedule.cc – see validationschedule.h.
// SPDX-License-Identifier: MIT
#include "doc/validationschedule/validationschedule.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>

#include "os/clock/clock.h"

namespace gps::doc {

void ValidationSchedule::Edited(os::Moment now) {
  due_ = now + wait_;  // a later edit waits again
  CancelRunning();
}

void ValidationSchedule::DueNow() {
  due_ = os::Moment{};  // before every now
  CancelRunning();
}

void ValidationSchedule::Asked() {
  held_ = false;
  DueNow();
}

void ValidationSchedule::Hold(bool held) {
  held_ = held;
  if (held) Cancel();
}

void ValidationSchedule::Cancel() {
  due_.reset();
  CancelRunning();
}

std::optional<std::chrono::milliseconds> ValidationSchedule::DueIn(
    os::Moment now) const {
  if (!due_ || held_ || running()) return std::nullopt;
  return std::max(std::chrono::milliseconds(0),
                  std::chrono::ceil<std::chrono::milliseconds>(*due_ - now));
}

int ValidationSchedule::Started() {
  due_.reset();
  cancel_wanted_ = false;
  running_ = ++last_id_;
  return running_;
}

void ValidationSchedule::Finished(int id) {
  if (id != running_) return;
  running_ = 0;
  cancel_wanted_ = false;
}

void ValidationSchedule::Took(double ms) {
  constexpr double kShare = 0.25;
  wait_ = std::clamp(
      std::chrono::milliseconds(static_cast<std::int64_t>(ms * kShare)), kWait,
      kLongestWait);
}

void ValidationSchedule::CancelRunning() {
  if (running()) cancel_wanted_ = true;
}

}  // namespace gps::doc
