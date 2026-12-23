// backups_test.cc – doc.backups: written, listed in order, removed.
// SPDX-License-Identifier: MIT
#include "doc/backups/backups.h"

#include <cstdio>
#include <string>

#include "os/files/files.h"
#include "testing/check.h"

int main() {
  const gps::os::TempFolder tmp("gps-v3-backups");
  gps::doc::Backups backups(tmp.path() + "/backups");

  std::puts("-- none in a folder that is not there");
  GPS_CHECK(backups.List().empty());

  std::puts("-- two written: listed in the order made, read back");
  const std::string a = backups.NewId();
  GPS_CHECK(!backups.Write({a, "/x/a.conf", "[gstpipestudio]\n"}));
  const std::string b = backups.NewId();
  GPS_CHECK(a != b);
  GPS_CHECK(!backups.Write({b, "", "untitled"}));
  auto list = backups.List();
  GPS_CHECK(list.size() == 2 && list[0].id == a && list[1].id == b);
  GPS_CHECK(list[0].path == "/x/a.conf" && list[0].text == "[gstpipestudio]\n");
  GPS_CHECK(list[1].path.empty() && list[1].text == "untitled");

  std::puts("-- written again: the same one; a text without its .path is none");
  GPS_CHECK(!backups.Write({a, "/x/a.conf", "changed"}));
  GPS_CHECK(!gps::os::WriteFileAtomic(tmp.path() + "/backups/z.conf", "half"));
  list = backups.List();
  GPS_CHECK(list.size() == 2 && list[0].text == "changed");

  GPS_CHECK(!list[0].file_text);
  GPS_CHECK(!backups.Write({a, "/x/a.conf", "changed", "the file's"}));
  GPS_CHECK(backups.List()[0].file_text == "the file's");

  std::puts("-- removed");
  backups.Remove(a);
  list = backups.List();
  GPS_CHECK(list.size() == 1 && list[0].id == b);
  return gps::testing::Finish("backups_test");
}
