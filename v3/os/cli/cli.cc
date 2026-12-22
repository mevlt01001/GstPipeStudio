// cli.cc – see cli.h.
// SPDX-License-Identifier: MIT
#include "os/cli/cli.h"

#include <fcntl.h>
#include <signal.h>
#include <sys/poll.h>
#include <sys/time.h>
#include <sys/types.h>
#include <unistd.h>

#include <cstdint>
#include <cstdio>
#include <string>

namespace gps::os {
namespace {

volatile sig_atomic_t g_stop = 0;
std::int64_t g_force_end_ms = 0;

void OnStop(int) {
  if (g_stop) return;
  g_stop = 1;
  itimerval cut{};
  cut.it_value.tv_sec = g_force_end_ms / 1000;
  cut.it_value.tv_usec = (g_force_end_ms % 1000) * 1000;
  setitimer(ITIMER_REAL, &cut, nullptr);
}

// This program's file; argv[0] may be a name in PATH or a link.
std::string Program() {
  char path[4096];
  const ssize_t n = readlink("/proc/self/exe", path, sizeof path);
  return {path, n > 0 ? static_cast<size_t>(n) : 0};
}

std::string NameOf(const std::string& path) {
  return path.substr(path.find_last_of('/') + 1);
}

}  // namespace

JsonOut::JsonOut() {
  std::fflush(stdout);
  saved_ = fcntl(
      1, F_DUPFD_CLOEXEC,
      3);  // ours alone: a child that held it would keep our reader waiting
  dup2(2, 1);
}

void JsonOut::Line(const std::string& json) {
  const std::string text = json + "\n";
  for (size_t done = 0; done < text.size();) {
    const ssize_t n = write(saved_, text.data() + done, text.size() - done);
    if (n <= 0) break;
    done += static_cast<size_t>(n);
  }
}

void CatchStopSignals(std::int64_t force_end_ms) {
  g_force_end_ms = force_end_ms;
  struct sigaction action{};
  action.sa_handler = OnStop;
  sigaction(SIGINT, &action, nullptr);
  sigaction(SIGTERM, &action, nullptr);
}

bool StopRequested() { return g_stop != 0; }

std::string ProgramFolder() {
  const std::string program = Program();
  return program.substr(0, program.find_last_of('/'));
}

bool Helped(int argc, char** argv, std::string text) {
  if (argc != 2) return false;
  const std::string asked = argv[1];
  if (asked != "-h" && asked != "--help") return false;
  const std::string built = NameOf(Program()), called = NameOf(argv[0]);
  for (size_t at = 0; !built.empty() && !called.empty() &&
                      (at = text.find(built, at)) != std::string::npos;
       at += called.size()) {
    text.replace(at, built.size(), called);
  }
  std::fputs(text.c_str(), stdout);
  return true;
}

bool InputEnded() {
  pollfd in{0, POLLIN | POLLRDHUP, 0};
  return poll(&in, 1, 0) == 1 &&
         (in.revents & (POLLHUP | POLLRDHUP | POLLERR)) != 0;
}

}  // namespace gps::os
