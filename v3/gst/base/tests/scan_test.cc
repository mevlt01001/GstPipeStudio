// scan_test.cc – a plugin folder shown to this process.
// SPDX-License-Identifier: MIT
#include <cstdlib>
#include <string>

#include <gst/gst.h>

#include "gst/base/init.h"
#include "os/files/files.h"
#include "testing/check.h"

int main(int argc, char** argv) {
  std::string error;
  GPS_CHECK(gps::gst::Init(&argc, &argv, &error));
  // What lets several video windows play at once (seen with two
  // autovideosinks: Xlib aborted).
  GPS_CHECK(g_getenv("GST_GL_XINITTHREADS") != nullptr);
  auto known = [] {
    GstElementFactory* f = gst_element_factory_find("gpstestsound");
    if (f) gst_object_unref(f);
    return f != nullptr;
  };
  GPS_CHECK(!known());
  const gps::os::TempFolder tmp("gps-scan");
  const std::string folder = tmp.path() + "/plugins";
  gps::gst::ScanPlugins(folder);  // no such folder: no harm
  GPS_CHECK(!known());
  GPS_CHECK(!gps::os::CopyFile(
      std::string(std::getenv("GPS_TEST_PLUGINS")) + "/libgpstestsound.so",
      folder + "/inner/libgpstestsound.so"));  // makes the folders
  gps::gst::ScanPlugins(folder);
  GPS_CHECK(known());
  return gps::testing::Finish("scan_test");
}
