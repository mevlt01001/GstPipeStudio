// cli_test.cc – a stop signal is a request, not an end; a child gets no copy of
// the saved stdout (the JSON line and fd redirection are tested on the gates).
// SPDX-License-Identifier: MIT
#include "os/cli/cli.h"

#include <fcntl.h>
#include <signal.h>

#include "testing/check.h"

namespace {

int inheritable() {  // file descriptors a child would get, besides 0, 1 and 2
  int n = 0;
  for (int fd = 3; fd < 256; ++fd) {
    const int flags = fcntl(fd, F_GETFD);
    n += flags >= 0 && !(flags & FD_CLOEXEC) ? 1 : 0;
  }
  return n;
}

}  // namespace

int main() {
  gps::os::CatchStopSignals(60'000);
  GPS_CHECK(!gps::os::StopRequested());
  raise(SIGTERM);
  GPS_CHECK(gps::os::StopRequested());  // still alive: the forced end is a
                                        // minute away

  const int before = inheritable();
  gps::os::JsonOut out;
  GPS_CHECK_EQ(inheritable(), before);
  return gps::testing::finish("cli_test");
}
