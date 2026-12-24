// support_test.cc – doc.support: what a report says, what it never says, and
// that it fits in a link.
// SPDX-License-Identifier: MIT
#include "doc/support/support.h"

#include <cstdio>
#include <string>

#include "testing/check.h"

using gps::testing::Contains;

int main() {
  gps::doc::SupportInfo info;
  info.title = "Run fails on alice-pc";
  info.action = "Opened /home/alice/cams/a.conf and pressed Run";
  info.validation = "error: no element nvinfer";
  info.log = {"first", "read /home/bob/x.conf", "alice ran it",
              "cannot open rtsp://admin:1234@10.0.0.5/door",
              std::string(285, '.') + " rtsp://admin:567890@10.0.0.5/door"};
  info.app = "0.1.0";
  info.system = "Ubuntu 22.04";
  info.arch = "x86_64";
  info.gstreamer = "1.20.3";
  info.nvidia_elements = 62;
  info.driver = "535.183.01";
  info.home = "/home/alice";
  info.user = "alice";
  info.host = "alice-pc";

  std::puts("-- nothing private leaves the computer");
  const std::string body = gps::doc::ReportBody(info);
  GPS_CHECK(!Contains(body, "alice") && !Contains(body, "bob"));
  GPS_CHECK(Contains(body, "Opened ~/cams/a.conf and pressed Run"));
  GPS_CHECK(Contains(body, "read ~/x.conf") && Contains(body, "<user> ran it"));
  GPS_CHECK(Contains(body, "cannot open rtsp://10.0.0.5/door"));
  GPS_CHECK(!Contains(body, "admin"));  // where a long line is cut either
  GPS_CHECK_EQ(gps::doc::ReportTitle(info), std::string("Run fails on <host>"));

  std::puts("-- what it says");
  GPS_CHECK(Contains(body, "- OS: Ubuntu 22.04 (x86_64)") &&
            Contains(body, "- GStreamer: 1.20.3 (NVIDIA elements: 62)") &&
            Contains(body, "- NVIDIA driver: 535.183.01") &&
            Contains(body, "- Last validation: error: no element nvinfer") &&
            Contains(body, "```\nfirst\n"));
  GPS_CHECK(Contains(gps::doc::ReportBody({}), "- GStreamer: not started") &&
            Contains(gps::doc::ReportBody({}), "(not recorded)"));
  GPS_CHECK_EQ(gps::doc::ReportTitle({}), std::string("Problem report"));

  std::puts("-- the link fits: the oldest lines go");
  for (int i = 0; i < 1000; ++i) {
    info.log.push_back("line " + std::to_string(i));
  }
  const std::string url = gps::doc::ReportUrl(info);
  GPS_CHECK(url.size() <= 6000 &&
            url.starts_with(
                "https://github.com/mevlt01001/GstPipeStudio/issues/new?title="
                "Run%20fails%20on%20%3Chost%3E&body="));
  GPS_CHECK(Contains(url, "line%20999") && !Contains(url, "line%200%0A"));
  return gps::testing::Finish("support_test");
}
