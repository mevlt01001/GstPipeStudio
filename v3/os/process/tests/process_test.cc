// process_test.cc – os.process: how a child starts, ends, is reached by
// signals, and what file descriptors it gets.
// SPDX-License-Identifier: MIT
#include "os/process/process.h"

#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/poll.h>
#include <unistd.h>

#include <cstdlib>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "testing/check.h"

namespace os = gps::os;
namespace testing = gps::testing;
using os::Process;

namespace {

os::Launch sh(const std::string& body) {
  os::Launch l;
  l.argv = {"/bin/sh", "-c", body};
  return l;
}

std::unique_ptr<Process> started(const os::Launch& l) {
  auto r = Process::start(l);
  GPS_CHECK(std::holds_alternative<std::unique_ptr<Process>>(r));
  return std::holds_alternative<std::unique_ptr<Process>>(r)
             ? std::move(std::get<std::unique_ptr<Process>>(r))
             : nullptr;
}

// Runs it and returns every line of its stdout and stderr, merged.
std::vector<std::string> output(os::Launch l) {
  int ends[2];
  GPS_CHECK(pipe2(ends, O_CLOEXEC) == 0);
  l.out = l.err = ends[1];
  auto p = started(l);
  close(ends[1]);
  std::vector<std::string> out;
  os::Lines lines;
  fcntl(ends[0], F_SETFL, O_NONBLOCK);
  for (bool open = true; open;) {
    pollfd in{ends[0], POLLIN, 0};
    poll(&in, 1, 1000);
    open = lines.read(ends[0]);
    while (auto line = lines.next()) out.push_back(*line);
  }
  if (const std::string last = lines.rest(); !last.empty()) {
    out.push_back(last + " (no newline)");
  }
  close(ends[0]);
  GPS_CHECK(p && p->WaitExit(-1));
  return out;
}

}  // namespace

int main() {
  {
    auto p = started(sh("exit 3"));
    GPS_CHECK(p && p->WaitExit(-1));
    GPS_CHECK_EQ(p->ExitCode(), 3);
    GPS_CHECK_EQ(p->ExitText(), std::string("exited unexpectedly (code 3)"));
    p->signal(SIGTERM);  // nothing: it has ended
  }
  {
    auto p = started(sh("kill -SEGV $$"));
    GPS_CHECK(p && p->WaitExit(-1));
    GPS_CHECK_EQ(p->ExitCode(), -1);
    GPS_CHECK_EQ(p->ExitText(), std::string("crashed (signal 11)"));
  }
  {
    os::Launch l;
    l.argv = {"/nonexistent/program"};
    auto r = Process::start(l);
    GPS_CHECK(std::holds_alternative<std::string>(r) &&
              testing::contains(std::get<std::string>(r), "No such file"));
  }
  {
    setenv("GPS_PROCESS_TEST", "inherited", 1);
    setenv("GPS_PROCESS_OTHER", "kept", 1);
    os::Launch l =
        sh("echo $GPS_PROCESS_TEST $GPS_PROCESS_OTHER; echo to-stderr >&2; "
           "printf tail");
    l.env = {{"GPS_PROCESS_TEST", "set"}};
    const auto lines = output(l);
    GPS_CHECK(lines == std::vector<std::string>(
                           {"set kept", "to-stderr", "tail (no newline)"}));
  }
  {
    // Without in, out and err the child has /dev/null: reading ends at once,
    // writing is no error.
    auto p = started(sh("read x; echo out; echo err >&2; exit 5"));
    GPS_CHECK(p && p->WaitExit(2000));
    GPS_CHECK_EQ(p->ExitCode(), 5);
  }
  {
    auto p = started(sh("sleep 30"));
    GPS_CHECK(p && !p->WaitExit(50));
    p->signal(SIGTERM);
    GPS_CHECK(p->WaitExit(2000));
    GPS_CHECK_EQ(p->ExitText(), std::string("crashed (signal 15)"));
  }
  {
    // Its own group: what it started ends with it. Each process holds the
    // pipe's write end; its end says all are gone.
    for (const bool by_signal : {true, false}) {
      int ends[2];
      GPS_CHECK(pipe2(ends, O_CLOEXEC) == 0);
      os::Launch l = sh("sleep 30 & sleep 30");
      l.out = ends[1];
      l.own_group = true;
      auto p = started(l);
      close(ends[1]);
      usleep(100'000);
      if (by_signal) {
        p->signal(SIGTERM);
      } else {
        p.reset();
      }
      pollfd in{ends[0], POLLIN, 0};
      GPS_CHECK(poll(&in, 1, 2000) == 1 && (in.revents & POLLHUP));
      close(ends[0]);
    }
  }
  {
    // A parent without stdin: its low descriptors are reused by the pipes; the
    // child's are still right.
    const int saved = fcntl(0, F_DUPFD_CLOEXEC, 10);
    close(0);
    const auto lines = output(sh("echo fine"));
    GPS_CHECK(lines == std::vector<std::string>({"fine"}));
    os::Launch bad;
    bad.argv = {"/nonexistent/program"};
    GPS_CHECK(std::holds_alternative<std::string>(Process::start(bad)));
    dup2(saved, 0);
    close(saved);
  }
  GPS_CHECK(testing::contains(os::FindProgram("sh"), "/sh"));
  GPS_CHECK_EQ(os::FindProgram("no-such-program-xyz"), std::string());
  return gps::testing::finish("process_test");
}
