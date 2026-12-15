// badge_test.cc – the badge rule as a table.
// SPDX-License-Identifier: MIT
#include "nvidia/badge/badge.h"

#include "testing/check.h"

int main() {
  using gps::nvidia::badge;
  CHECK(badge("nvvideoconvert", "nvvideoconvert"));
  CHECK(badge("deepstream", "nvstreammux"));
  CHECK(badge("nvdsgst_infer", "x"));
  CHECK(badge("x", "deepstream-thing"));
  CHECK(!badge("videotestsrc", "videotestsrc"));
  CHECK(!badge("coreelements", "fakesink"));
  CHECK(!badge("", ""));
  CHECK(!badge("envelope", "anv"));  // a prefix, not a part of the name
  return gps::testing::finish("badge_test");
}
