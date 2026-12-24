// clock.h – how long it is since a moment.
// Secret: which clock measures it (monotonic: a changed wall clock does not
// move it), how its unit is spelled, and how a length of time is told.
// SPDX-License-Identifier: MIT
#ifndef GPS_OS_CLOCK_CLOCK_H_
#define GPS_OS_CLOCK_CLOCK_H_

#include <chrono>
#include <string>

namespace gps::os {

// A moment to measure from; only Now() makes one.
using Moment = std::chrono::steady_clock::time_point;

Moment Now();
// Milliseconds since the moment, with their fraction; never below 0.
double MsSince(Moment since);
// As a person says it: "40 ms", "3.5 s", "2 min 5 s", "1 h 20 min".
std::string InWords(double ms);

}  // namespace gps::os

#endif  // GPS_OS_CLOCK_CLOCK_H_
