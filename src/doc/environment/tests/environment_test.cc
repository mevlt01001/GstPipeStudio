// environment_test.cc – GStreamer that cannot start, an old one, a ready one.
// SPDX-License-Identifier: MIT
#include "doc/environment/environment.h"

#include <cstdio>
#include <string>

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
  return gps::testing::Finish("environment_test");
}
