// clock_test.cc – MsSince counts the milliseconds since a moment; a length of
// time as it is said.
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
  using gps::os::InWords;
  GPS_CHECK_EQ(InWords(0), "0 ms");
  GPS_CHECK_EQ(InWords(40.4), "40 ms");
  GPS_CHECK_EQ(InWords(3456), "3.5 s");
  GPS_CHECK_EQ(InWords(10000), "10 s");
  GPS_CHECK_EQ(InWords(59970), "1 min");
  GPS_CHECK_EQ(InWords(125400), "2 min 5 s");
  GPS_CHECK_EQ(InWords(3.6e6), "1 h");
  GPS_CHECK_EQ(InWords(4.83e6), "1 h 20 min");
  return gps::testing::Finish("clock_test");
}
