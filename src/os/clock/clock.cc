// clock.cc – see clock.h.
// SPDX-License-Identifier: MIT
#include "os/clock/clock.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <string>

namespace gps::os {

Moment Now() { return std::chrono::steady_clock::now(); }

double MsSince(Moment since) {
  return std::chrono::duration<double, std::chrono::milliseconds::period>(
             Now() - since)
      .count();
}

std::string InWords(double ms) {
  if (ms < 100) return std::to_string(std::lround(std::max(ms, 0.0))) + " ms";
  // To a tenth of a second first: 59.97 s is a minute.
  const std::int64_t tenths = std::llround(ms / 100);
  const std::int64_t s = tenths / 10;
  const auto pair = [](std::int64_t large, const char* unit, std::int64_t small,
                       const char* small_unit) {
    return std::to_string(large) + unit +
           (small > 0 ? " " + std::to_string(small) + small_unit : "");
  };
  if (s >= 3600) return pair(s / 3600, " h", s % 3600 / 60, " min");
  if (s >= 60) return pair(s / 60, " min", s % 60, " s");
  return std::to_string(s) +
         (tenths % 10 > 0 ? "." + std::to_string(tenths % 10) : "") + " s";
}

}  // namespace gps::os
