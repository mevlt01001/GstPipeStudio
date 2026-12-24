// environment_test.cc – GStreamer that cannot start, an old one, a ready one.
// SPDX-License-Identifier: MIT
#include "doc/environment/environment.h"

#include <cstdio>
#include <string>
#include <vector>

#include "model/catalog/catalog.h"
#include "testing/check.h"

using gps::doc::Check;
using gps::doc::Readiness;
using gps::model::VersionInfo;

namespace {

VersionInfo Gst(int major, int minor, int micro) {
  VersionInfo v;
  v.gstreamer.major = major;
  v.gstreamer.minor = minor;
  v.gstreamer.micro = micro;
  v.gstreamer.version = std::to_string(major) + "." + std::to_string(minor) +
                        "." + std::to_string(micro);
  return v;
}

}  // namespace

int main() {
  std::puts("-- gst::init failed: why, whatever the version");
  Readiness r = Check("no plugins found", Gst(1, 22, 0));
  GPS_CHECK(!r.ready);
  GPS_CHECK_EQ(r.text, "GStreamer cannot start: no plugins found");
  GPS_CHECK(!Check("", VersionInfo{}).ready);

  std::puts("-- too old: below 1.20");
  r = Check("", Gst(1, 18, 5));
  GPS_CHECK(!r.ready);
  GPS_CHECK_EQ(r.text, "GStreamer 1.18.5 is too old: 1.20 or newer is needed");
  GPS_CHECK(!Check("", Gst(0, 99, 0)).ready);

  std::puts("-- ready: the status bar's text");
  r = Check("", Gst(1, 20, 3));
  GPS_CHECK(r.ready);
  GPS_CHECK_EQ(r.text, "GStreamer 1.20.3");
  VersionInfo nvidia = Gst(2, 0, 0);
  nvidia.nvidia.present = true;
  nvidia.nvidia.elements = 57;
  GPS_CHECK_EQ(Check("", nvidia).text, "GStreamer 2.0.0 · NVIDIA elements: 57");

  std::puts("-- what most people need: told with one command for all of it");
  std::vector<gps::model::FactoryEntry> installed;
  for (const char* name : {"videoconvert", "rtspsrc", "h265parse", "avdec_h264",
                           "ximagesink", "glimagesink"}) {
    installed.push_back({});
    installed.back().factory = name;
  }
  const auto lacking = gps::doc::Lacking(installed, false);
  GPS_CHECK_EQ(lacking.size(), 3U);
  GPS_CHECK_EQ(lacking[0].part.element, "x264enc");
  GPS_CHECK_EQ(lacking[0].part.package, "gstreamer1.0-plugins-ugly");
  GPS_CHECK_EQ(gps::doc::InstallCommand(lacking),
               "sudo apt install gstreamer1.0-plugins-ugly gstreamer1.0-alsa "
               "build-essential cmake ninja-build pkg-config "
               "libgstreamer1.0-dev libgstreamer-plugins-base1.0-dev");
  installed.push_back({});
  installed.back().factory = "x264enc";
  installed.push_back({});
  installed.back().factory = "alsasink";
  GPS_CHECK(gps::doc::Lacking(installed, true).empty());
  GPS_CHECK_EQ(gps::doc::InstallCommand({}), "");
  return gps::testing::Finish("environment_test");
}
