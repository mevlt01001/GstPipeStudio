// clock.cc – how long it is since a moment, in milliseconds.
// SPDX-License-Identifier: MIT
#include "os/clock/clock.h"

#include <chrono>

namespace gps::os {

Moment Now() { return std::chrono::steady_clock::now(); }

double MsSince(Moment since) {
  return std::chrono::duration<double, std::chrono::milliseconds::period>(
             Now() - since)
      .count();
}

}  // namespace gps::os
