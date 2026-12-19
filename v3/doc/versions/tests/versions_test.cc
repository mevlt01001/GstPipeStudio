// versions_test.cc – doc.versions: kept before a save goes over a file, not
// when there is nothing to keep, newest first, only the newest kept.
// SPDX-License-Identifier: MIT
#include "doc/versions/versions.h"

#include <cstdio>
#include <string>
#include <vector>

#include "os/files/files.h"
#include "testing/check.h"

int main() {
  const gps::os::TempFolder tmp("gps-v3-versions");
  const std::string file = tmp.path() + "/cam.conf";

  std::puts("-- nothing to keep: no file yet, or the same text");
  GPS_CHECK(!gps::doc::KeepVersion(file, "one"));
  GPS_CHECK(gps::doc::Versions(file).empty());
  GPS_CHECK(!gps::os::WriteFileAtomic(file, "one"));
  GPS_CHECK(!gps::doc::KeepVersion(file, "one"));
  GPS_CHECK(gps::doc::Versions(file).empty());

  std::puts("-- kept beside it, newest first");
  GPS_CHECK(!gps::doc::KeepVersion(file, "two"));
  GPS_CHECK(!gps::os::WriteFileAtomic(file, "two"));
  GPS_CHECK(!gps::doc::KeepVersion(file, "three"));
  const auto v = gps::doc::Versions(file);
  GPS_CHECK(v.size() == 2 && *gps::os::ReadFile(v[0].path) == "two" &&
            *gps::os::ReadFile(v[1].path) == "one");
  GPS_CHECK(gps::testing::Contains(
      v[0].path, tmp.path() + "/.gpsstudio/history/cam.conf/"));
  GPS_CHECK(v[0].saved.size() >= 24 && v[0].saved[10] == 'T' &&
            v[0].saved[13] == ':' && v[0].saved.back() == 'Z');
  GPS_CHECK(gps::os::FilesIn(tmp.path(), ".conf").size() == 1);  // not listed

  std::puts("-- only the newest are kept");
  for (int i = 0; i < gps::doc::kVersionsKept + 5; ++i) {
    GPS_CHECK(!gps::doc::KeepVersion(file, "x" + std::to_string(i)));
  }
  const auto all = gps::doc::Versions(file);
  GPS_CHECK_EQ(static_cast<int>(all.size()), gps::doc::kVersionsKept);
  return gps::testing::Finish("versions_test");
}
