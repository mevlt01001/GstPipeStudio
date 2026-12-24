// launchtext_test.cc – what is stripped from a pasted command, and which texts
// are one.
// SPDX-License-Identifier: MIT
#include "doc/launchtext/launchtext.h"

#include <string>
#include <variant>

#include "doc/launchsyntax/launchsyntax.h"
#include "model/plan/plan.h"
#include "testing/check.h"

using gps::doc::LooksLikeLaunch;
using gps::doc::NormalizeLaunch;

namespace {

// What doc.launchsyntax writes for a shell means the same when it is pasted.
void ThereAndBack() {
  for (const std::string value : {"a b",
                                  "a  b\"c",
                                  "it's",
                                  "a!b",
                                  "a ! b",
                                  "x;y",
                                  "$HOME",
                                  "`id`",
                                  "a\\b",
                                  "a\\\\b c",
                                  "two\nlines",
                                  "\ttab",
                                  "{\"a\": [1, 2]}",
                                  "(x)",
                                  "ğü",
                                  "",
                                  " ",
                                  "\"",
                                  "'",
                                  "#",
                                  "~",
                                  "*"}) {
    gps::model::Plan plan;
    plan.elements = {{"a", "filesrc", {{"location", value}}, {}},
                     {"b", "fakesink", {{"name-of", "x y"}}, {}}};
    plan.links = {
        {{"a", "src", -1}, {"b", "sink"}, "a/b, c=(string)\"d e\"", {}}};
    const gps::doc::LaunchText written = gps::doc::LaunchOf(plan);
    GPS_CHECK(written.left_out.empty());
    const auto read = gps::doc::ReadLaunch(NormalizeLaunch(written.text));
    const auto* described = std::get_if<gps::doc::Described>(&read);
    if (!described || described->elements.size() != 2 ||
        described->links.size() != 1) {
      GPS_CHECK_EQ(written.text, value);
      continue;
    }
    GPS_CHECK_EQ(described->elements[0].props.at("location"), value);
    GPS_CHECK_EQ(described->elements[1].props.at("name-of"),
                 std::string("x y"));
    GPS_CHECK_EQ(described->links[0].caps,
                 std::string("a/b,c=(string)\"d e\""));
  }
}

}  // namespace

int main() {
  const std::string plain = "videotestsrc ! fakesink";
  GPS_CHECK_EQ(
      NormalizeLaunch("GST_PLUGIN_PATH=/tmp/p gst-launch-1.0 -e -v \\\n  "
                      "videotestsrc ! fakesink"),
      plain);
  GPS_CHECK_EQ(
      NormalizeLaunch(
          "gst-launch --verbose --no-position videotestsrc \\\r\n! fakesink"),
      plain);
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

  // The shell's quotes and backslashes go, GStreamer's stay.
  const std::string caps = "videotestsrc ! video/x-raw,width=640 ! fakesink";
  GPS_CHECK_EQ(
      NormalizeLaunch("videotestsrc ! 'video/x-raw,width=640' ! fakesink"),
      caps);
  GPS_CHECK_EQ(NormalizeLaunch("gst-launch-1.0 videotestsrc ! "
                               "\"video/x-raw,width=640\" \\ \n ! fakesink"),
               caps);  // a space behind the line's last backslash too
  GPS_CHECK_EQ(NormalizeLaunch("nvarguscamerasrc ! "
                               "video/x-raw\\(memory:NVMM\\) ! fakesink"),
               std::string("nvarguscamerasrc ! video/x-raw(memory:NVMM) ! "
                           "fakesink"));
  GPS_CHECK_EQ(NormalizeLaunch("gst-launch-1.0 filesrc location='a b' ! x"),
               std::string("filesrc location=a\\ b ! x"));
  GPS_CHECK_EQ(NormalizeLaunch("filesrc location=\"a b\" ! x"),
               std::string("filesrc location=\"a b\" ! x"));  // no shell's
  // What is not the command's.
  GPS_CHECK_EQ(NormalizeLaunch("gst-launch-1.0 " + plain + " 2>&1 | tee log"),
               plain);
  GPS_CHECK_EQ(NormalizeLaunch("/usr/bin/gst-launch-1.0 " + plain + "; ls"),
               plain);
  GPS_CHECK_EQ(
      NormalizeLaunch("gst-launch-1.0 souphttpsrc location=http://a/b?c=1&d=2"),
      std::string("souphttpsrc location=http://a/b?c=1&d=2"));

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
  ThereAndBack();
  return gps::testing::Finish("launchtext_test");
}
