// scan_test.cc – a plugin folder shown to this process; an error's words.
// SPDX-License-Identifier: MIT
#include <cstdlib>
#include <string>

#include <gst/gst.h>

#include "gst/base/gst.h"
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

  // The last line of the debug text says what happened; the others say where.
  GError* no = g_error_new(GST_RESOURCE_ERROR, GST_RESOURCE_ERROR_NOT_FOUND,
                           "Could not open it.");
  using gps::gst::ErrorText;
  GPS_CHECK_EQ(ErrorText(no, "x.c(12): open ():\nNo such file"),
               "Could not open it. (No such file)");
  GPS_CHECK_EQ(ErrorText(no, "x.c(12): open ():"), "Could not open it.");
  GPS_CHECK_EQ(ErrorText(no, "x.c(12): open ():\n"), "Could not open it.");
  GPS_CHECK_EQ(ErrorText(no, nullptr), "Could not open it.");
  GPS_CHECK_EQ(ErrorText(nullptr, nullptr), "unknown problem");
  g_error_free(no);
  return gps::testing::Finish("scan_test");
}
