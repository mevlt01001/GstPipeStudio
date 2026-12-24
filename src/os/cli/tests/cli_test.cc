// cli_test.cc – a stop signal is a request, not an end; a child gets no copy of
// the saved stdout (the JSON line and fd redirection are tested on the
// programs).
// SPDX-License-Identifier: MIT
#include "os/cli/cli.h"

#include <fcntl.h>
#include <signal.h>

#include "testing/check.h"

namespace {

int Inheritable() {  // file descriptors a child would get, besides 0, 1 and 2
  int n = 0;
  for (int fd = 3; fd < 256; ++fd) {
    const int flags = fcntl(fd, F_GETFD);
    n += flags >= 0 && !(flags & FD_CLOEXEC) ? 1 : 0;
  }
  return n;
}

}  // namespace

int main() {
  char name[] = "/x/cli_test-mine", help[] = "--help", other[] = "help";
  char* asked[] = {name, help};
  char* not_asked[] = {name, other};
  // On stdout: "Usage: cli_test-mine", the name it was called by.
  GPS_CHECK(gps::os::Answered(2, asked, "Usage: cli_test\n", ""));
  GPS_CHECK(!gps::os::Answered(2, not_asked, "", "") &&
            !gps::os::Answered(1, asked, "", ""));

  GPS_CHECK_EQ(gps::os::InShell("/srv/door-1.conf"), "/srv/door-1.conf");
  GPS_CHECK_EQ(gps::os::InShell("a ! b"), "'a ! b'");
  GPS_CHECK_EQ(gps::os::InShell("it's"), R"('it'\''s')");
  GPS_CHECK_EQ(gps::os::InShell(""), "''");

  gps::os::CatchStopSignals(60'000);
  GPS_CHECK(!gps::os::StopRequested());
  raise(SIGTERM);
  GPS_CHECK(gps::os::StopRequested());  // still alive: the forced end is a
                                        // minute away

  const int before = Inheritable();
  gps::os::JsonOut out;
  GPS_CHECK_EQ(Inheritable(), before);
  return gps::testing::Finish("cli_test");
}
