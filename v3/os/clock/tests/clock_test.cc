// clock_test.cc – MsSince counts the milliseconds since a moment.
// SPDX-License-Identifier: MIT
#include "os/clock/clock.h"

#include <chrono>
#include <thread>

#include "testing/check.h"

int main() {
  const gps::os::Moment begin = gps::os::Now();
  GPS_CHECK(gps::os::MsSince(begin) >= 0);
  std::this_thread::sleep_for(std::chrono::milliseconds(20));
  const double ms = gps::os::MsSince(begin);
  GPS_CHECK(ms >= 20 && ms < 5000);
  GPS_CHECK(gps::os::MsSince(gps::os::Now()) < ms);
  return gps::testing::Finish("clock_test");
}
