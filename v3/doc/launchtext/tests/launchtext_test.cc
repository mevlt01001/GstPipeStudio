// launchtext_test.cc – what is stripped from a pasted command, and which texts
// are one (v2 pipeline_test launchTextHelpers).
// SPDX-License-Identifier: MIT
#include "doc/launchtext/launchtext.h"

#include <string>

#include "testing/check.h"

using gps::doc::LooksLikeLaunch;
using gps::doc::NormalizeLaunch;

int main() {
  const std::string plain = "videotestsrc ! fakesink";
  GPS_CHECK_EQ(
      NormalizeLaunch("GST_PLUGIN_PATH=/tmp/p gst-launch-1.0 -e -v \\\n  "
                      "videotestsrc ! fakesink"),
      plain);
  GPS_CHECK_EQ(
      NormalizeLaunch(
          "gst-launch --verbose --no-position videotestsrc \\\r\n! fakesink"),
      std::string("videotestsrc  ! fakesink"));
  GPS_CHECK_EQ(NormalizeLaunch("A='x y' B=2 videotestsrc ! fakesink"),
               plain);  // assignments before a description
  GPS_CHECK_EQ(NormalizeLaunch("  " + plain + "\n"), plain);
  GPS_CHECK_EQ(NormalizeLaunch("name=value"),
               std::string("name=value"));  // no command and no "!": not an
                                            // assignment before one
  GPS_CHECK_EQ(NormalizeLaunch("gst-launch-1.0 -x videotestsrc"),
               std::string("-x videotestsrc"));  // an unknown flag stays
  GPS_CHECK_EQ(NormalizeLaunch(" \n "), std::string(""));
  GPS_CHECK_EQ(NormalizeLaunch("gst-launch-1.0 -e"), std::string(""));

  GPS_CHECK(
      LooksLikeLaunch("GST_DEBUG=3 gst-launch-1.0 -e videotestsrc ! fakesink"));
  GPS_CHECK(LooksLikeLaunch("videotestsrc ! queue ! autovideosink"));
  GPS_CHECK(LooksLikeLaunch("gst-launch-1.0 videotestsrc"));
  GPS_CHECK(!LooksLikeLaunch("[pipeline]\nformat=1\n\nelement a videotestsrc"));
  GPS_CHECK(!LooksLikeLaunch("element a videotestsrc"));
  GPS_CHECK(!LooksLikeLaunch("# comment"));
  GPS_CHECK(!LooksLikeLaunch("what a day!"));
  GPS_CHECK(!LooksLikeLaunch("say 'a ! b'"));
  GPS_CHECK(!LooksLikeLaunch(""));
  return gps::testing::finish("launchtext_test");
}
