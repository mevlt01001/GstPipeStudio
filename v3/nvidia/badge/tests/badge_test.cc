// badge_test.cc – the badge rule as a table.
// SPDX-License-Identifier: MIT
#include "nvidia/badge/badge.h"

#include "testing/check.h"

int main() {
  using gps::nvidia::Badge;
  GPS_CHECK(Badge("nvvideoconvert", "nvvideoconvert"));
  GPS_CHECK(Badge("deepstream", "nvstreammux"));
  GPS_CHECK(Badge("nvdsgst_infer", "x"));
  GPS_CHECK(Badge("x", "deepstream-thing"));
  GPS_CHECK(!Badge("videotestsrc", "videotestsrc"));
  GPS_CHECK(!Badge("coreelements", "fakesink"));
  GPS_CHECK(!Badge("", ""));
  GPS_CHECK(!Badge("envelope", "anv"));  // a prefix, not a part of the name
  return gps::testing::Finish("badge_test");
}
