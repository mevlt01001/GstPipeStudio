// scan_test.cc – a plugin folder shown to this process.
// SPDX-License-Identifier: MIT
#include <unistd.h>

#include <cstdlib>
#include <filesystem>
#include <string>

#include <gst/gst.h>

#include "gst/base/init.h"
#include "testing/check.h"

int main(int argc, char** argv) {
  std::string error;
  GPS_CHECK(gps::gst::init(&argc, &argv, &error));
  auto known = [] {
    GstElementFactory* f = gst_element_factory_find("gpstestsound");
    if (f) gst_object_unref(f);
    return f != nullptr;
  };
  GPS_CHECK(!known());
  namespace fs = std::filesystem;
  const fs::path folder =
      fs::temp_directory_path() / ("gps-scan-" + std::to_string(getpid()));
  gps::gst::ScanPlugins(folder);  // no such folder: no harm
  GPS_CHECK(!known());
  fs::create_directories(folder / "inner");
  fs::copy_file(
      fs::path(std::getenv("GPS_TEST_PLUGINS")) / "libgpstestsound.so",
      folder / "inner/libgpstestsound.so");
  gps::gst::ScanPlugins(folder);
  GPS_CHECK(known());
  fs::remove_all(folder);
  return gps::testing::finish("scan_test");
}
