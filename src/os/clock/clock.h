// clock.h – how long it is since a moment, in milliseconds.
// Secret (C57): which clock measures it (monotonic: a changed wall clock does
// not move it) and how its unit is spelled.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_OS_CLOCK_CLOCK_H_
#define GPS_V3_OS_CLOCK_CLOCK_H_

#include <chrono>

namespace gps::os {

// A moment to measure from; only Now() makes one.
using Moment = std::chrono::steady_clock::time_point;

Moment Now();
// Milliseconds since the moment, with their fraction; never below 0.
double MsSince(Moment since);

}  // namespace gps::os

#endif  // GPS_V3_OS_CLOCK_CLOCK_H_
