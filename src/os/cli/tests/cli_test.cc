// cli_test.cc – a stop signal is a request, not an end; a child gets no copy of
// the saved stdout; a table gives way whole rows and columns at a time (the
// JSON line and fd redirection are tested on the programs).
// SPDX-License-Identifier: MIT
#include "os/cli/cli.h"

#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <unistd.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>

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

// What stands on a terminal of that size after the table was drawn on it.
std::string Drawn(gps::os::JsonOut& out, int terminal, std::uint16_t columns,
                  std::uint16_t rows) {
  const winsize size{rows, columns, 0, 0};
  ioctl(terminal, TIOCSWINSZ, &size);
  out.Draw("t",
           "       In  Works for\n"
           "       /s         ms\n"
           "cam     —       0.25\n"
           "slow  130       3120",
           "");
  std::string text;
  char part[4096];
  while (!text.ends_with("\x1b[J")) {  // it may come in parts
    const ssize_t n = read(terminal, part, sizeof part);
    if (n <= 0) break;
    text.append(part, static_cast<std::size_t>(n));
  }
  for (const char* const control : {"\x1b[K", "\x1b[J", "\r"}) {
    const std::string gone = control;
    for (std::size_t at; (at = text.find(gone)) != std::string::npos;) {
      text.erase(at, gone.size());
    }
  }
  const std::size_t up = text.find('A');  // to where the last one began
  return text[0] == '\x1b' ? text.substr(up + 1) : text;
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

  const int terminal = posix_openpt(O_RDWR | O_NOCTTY | O_CLOEXEC);
  GPS_CHECK(grantpt(terminal) == 0 && unlockpt(terminal) == 0);
  const int its = open(ptsname(terminal), O_RDWR | O_NOCTTY | O_CLOEXEC);
  std::fflush(stdout);
  GPS_CHECK(dup2(its, 1) == 1);
  const int before = Inheritable();
  gps::os::JsonOut out;
  GPS_CHECK_EQ(Inheritable(), before);

  GPS_CHECK_EQ(Drawn(out, terminal, 20, 24),
               "t\n\n"
               "       In  Works for\n"
               "       /s         ms\n"
               "cam     —       0.25\n"
               "slow  130       3120\n\n");
  // One place less: the whole column goes, not the last digit.
  GPS_CHECK_EQ(Drawn(out, terminal, 19, 24),
               "t\n\n"
               "       In\n"
               "       /s\n"
               "cam     —\n"
               "slow  130\n"
               "… 1 more column:\nmake the window\nwider\n\n");
  GPS_CHECK_EQ(Drawn(out, terminal, 70, 7),
               "t\n\n"
               "       In  Works for\n"
               "       /s         ms\n"
               "… 2 more rows: make the window higher\n\n");
  GPS_CHECK_EQ(Drawn(out, terminal, 8, 24).substr(0, 28),
               "t\n\n    \n    \ncam \nslow\n… 2");
  return gps::testing::Finish("cli_test");
}
