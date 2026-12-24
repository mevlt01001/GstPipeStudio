// known_test.cc – what may be started here without asking.
// SPDX-License-Identifier: MIT
#include "doc/known/known.h"

#include <cstddef>
#include <cstdio>
#include <string>

#include "os/files/files.h"
#include "testing/check.h"

namespace os = gps::os;
using gps::doc::KnownFiles;

int main() {
  const os::TempFolder tmp("gps-known");
  const std::string list = tmp.path() + "/state/known";

  std::puts("-- a file from somewhere else is not, until it is asked for");
  const KnownFiles known(list, {"/usr/share/x/examples"});
  GPS_CHECK(!known.Has("/home/a/other.conf"));
  known.Add("/home/a/other.conf");
  GPS_CHECK(known.Has("/home/a/other.conf"));
  GPS_CHECK(!known.Has("/home/a/other.conf.conf"));

  std::puts("-- the next window knows it as well");
  GPS_CHECK(KnownFiles(list).Has("/home/a/other.conf"));

  std::puts("-- what came with the program is, and not what only looks so");
  GPS_CHECK(known.Has("/usr/share/x/examples/webcam.conf"));
  GPS_CHECK(!known.Has("/usr/share/x/examples-2/webcam.conf"));
  GPS_CHECK(!known.Has("/usr/share/x/examples/../../../tmp/a.conf"));

  std::puts("-- one name cannot bring another one in");
  known.Add("/tmp/a\n/tmp/b");
  GPS_CHECK(!known.Has("/tmp/a") && !known.Has("/tmp/b"));

  std::puts("-- it does not grow for ever: the oldest go");
  std::string many;
  for (std::size_t i = 0; i < KnownFiles::kMost; ++i) {
    many += "/home/a/" + std::to_string(i) + ".conf\n";
  }
  GPS_CHECK(!os::WriteFileAtomic(list, many));
  known.Add("/home/a/last.conf");
  GPS_CHECK(known.Has("/home/a/last.conf") && known.Has("/home/a/1.conf") &&
            !known.Has("/home/a/0.conf"));

  std::puts("-- without a list everything is");
  GPS_CHECK(KnownFiles("").Has("/any.conf"));
  return gps::testing::Finish("known_test");
}
