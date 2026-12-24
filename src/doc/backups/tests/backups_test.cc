// backups_test.cc – doc.backups: written, listed in order, removed.
// SPDX-License-Identifier: MIT
#include "doc/backups/backups.h"

#include <cstdio>
#include <optional>
#include <string>

#include "os/files/files.h"
#include "testing/check.h"

int main() {
  const gps::os::TempFolder tmp("gps-backups");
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

  std::puts("-- one from somewhere else, not checked yet: so it comes back");
  GPS_CHECK(!backups.List()[0].held);
  GPS_CHECK(!backups.Write({a, "", "a link's", std::nullopt, true}));
  GPS_CHECK(backups.List()[0].held);
  GPS_CHECK(!backups.Write({a, "/x/a.conf", "changed"}));
  GPS_CHECK(!backups.List()[0].held);

  std::puts(
      "-- two programs: each has its own, and only what is left is taken");
  {
    gps::doc::Backups second(tmp.path() + "/backups");
    GPS_CHECK(backups.List()[0].in_use && second.List()[1].in_use);
    GPS_CHECK(second.TakeLeft().empty());
    GPS_CHECK(!second.Write({second.NewId(), "", "the second's"}));
    GPS_CHECK(backups.List().size() == 3 && backups.TakeLeft().empty());
  }  // it ends without saving
  const auto left = backups.TakeLeft();
  GPS_CHECK(left.size() == 1 && left[0].text == "the second's");
  GPS_CHECK(backups.TakeLeft().empty());
  backups.Remove(left[0].id);

  std::puts("-- removed");
  backups.Remove(a);
  list = backups.List();
  GPS_CHECK(list.size() == 1 && list[0].id == b);
  return gps::testing::Finish("backups_test");
}
