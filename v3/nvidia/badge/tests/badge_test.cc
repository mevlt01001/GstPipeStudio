// badge_test.cc – the badge rule as a table.
// SPDX-License-Identifier: MIT
#include "nvidia/badge/badge.h"

#include "testing/check.h"

int main() {
  using gps::nvidia::badge;
  GPS_CHECK(badge("nvvideoconvert", "nvvideoconvert"));
  GPS_CHECK(badge("deepstream", "nvstreammux"));
  GPS_CHECK(badge("nvdsgst_infer", "x"));
  GPS_CHECK(badge("x", "deepstream-thing"));
  GPS_CHECK(!badge("videotestsrc", "videotestsrc"));
  GPS_CHECK(!badge("coreelements", "fakesink"));
  GPS_CHECK(!badge("", ""));
  GPS_CHECK(!badge("envelope", "anv"));  // a prefix, not a part of the name
  return gps::testing::finish("badge_test");
}
