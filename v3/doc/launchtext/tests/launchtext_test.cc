// launchtext_test.cc – what is stripped from a pasted command, and which texts
// are one (v2 pipeline_test launchTextHelpers).
// SPDX-License-Identifier: MIT
#include "doc/launchtext/launchtext.h"

#include "testing/check.h"

using gps::doc::looksLikeLaunch;
using gps::doc::normalizeLaunch;

int main() {
  const std::string plain = "videotestsrc ! fakesink";
  CHECK_EQ(normalizeLaunch("GST_PLUGIN_PATH=/tmp/p gst-launch-1.0 -e -v \\\n  "
                           "videotestsrc ! fakesink"),
           plain);
  CHECK_EQ(
      normalizeLaunch(
          "gst-launch --verbose --no-position videotestsrc \\\r\n! fakesink"),
      std::string("videotestsrc  ! fakesink"));
  CHECK_EQ(normalizeLaunch("A='x y' B=2 videotestsrc ! fakesink"),
           plain);  // assignments before a description
  CHECK_EQ(normalizeLaunch("  " + plain + "\n"), plain);
  CHECK_EQ(normalizeLaunch("name=value"),
           std::string("name=value"));  // no command and no "!": not an
                                        // assignment before one
  CHECK_EQ(normalizeLaunch("gst-launch-1.0 -x videotestsrc"),
           std::string("-x videotestsrc"));  // an unknown flag stays
  CHECK_EQ(normalizeLaunch(" \n "), std::string(""));
  CHECK_EQ(normalizeLaunch("gst-launch-1.0 -e"), std::string(""));

  CHECK(
      looksLikeLaunch("GST_DEBUG=3 gst-launch-1.0 -e videotestsrc ! fakesink"));
  CHECK(looksLikeLaunch("videotestsrc ! queue ! autovideosink"));
  CHECK(looksLikeLaunch("gst-launch-1.0 videotestsrc"));
  CHECK(!looksLikeLaunch("[pipeline]\nformat=1\n\nelement a videotestsrc"));
  CHECK(!looksLikeLaunch("element a videotestsrc"));
  CHECK(!looksLikeLaunch("# comment"));
  CHECK(!looksLikeLaunch("what a day!"));
  CHECK(!looksLikeLaunch("say 'a ! b'"));
  CHECK(!looksLikeLaunch(""));
  return gps::testing::finish("launchtext_test");
}
