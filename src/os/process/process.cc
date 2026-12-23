// process.cc – see process.h.
// SPDX-License-Identifier: MIT
#include "os/process/process.h"

#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

extern char** environ;

namespace gps::os {
namespace {

using Clock = std::chrono::steady_clock;

std::vector<std::string> Environment(const Env& set) {
  std::vector<std::string> out;
  for (char** e = environ; e && *e; ++e) {
    const std::string entry = *e;
    const std::string key = entry.substr(0, entry.find('='));
    bool replaced = false;
    for (const auto& [k, v] : set) replaced = replaced || k == key;
    if (!replaced) out.push_back(entry);
  }
  for (const auto& [k, v] : set) out.push_back(k + "=" + v);
  return out;
}

std::vector<char*> Pointers(std::vector<std::string>& texts) {
  std::vector<char*> out;
  for (std::string& t : texts) out.push_back(t.data());
  out.push_back(nullptr);
  return out;
}

// A file descriptor that closes itself.
struct Fd {
  int fd = -1;
  Fd() = default;
  explicit Fd(int fd) : fd(fd) {}
  Fd(const Fd&) = delete;
  Fd& operator=(const Fd&) = delete;
  ~Fd() { Shut(); }
  void Shut() {
    if (fd >= 0) close(fd);
    fd = -1;
  }
};

// A copy at 3 or above: dup2 onto 0, 1 and 2 then never meets its own source,
// nor another one of them.
int Above(int fd) { return fcntl(fd, F_DUPFD_CLOEXEC, 3); }

}  // namespace

std::variant<std::unique_ptr<Process>, std::string> Process::Start(
    const Launch& launch) {
  auto failed = [](int why) { return std::string(std::strerror(why)); };
  std::vector<std::string> arguments = launch.argv,
                           entries = Environment(launch.env);
  const std::vector<char*> argv = Pointers(arguments), envp = Pointers(entries);
  if (arguments.empty()) return failed(ENOENT);

  const Fd null(open("/dev/null", O_RDWR | O_CLOEXEC));
  if (null.fd < 0) return failed(errno);
  const int wanted[3] = {launch.in, launch.out, launch.err};
  Fd ends[3];
  for (int i = 0; i < 3; ++i) {
    ends[i].fd = Above(wanted[i] < 0 ? null.fd : wanted[i]);
    if (ends[i].fd < 0) return failed(errno);
  }
  int both[2];  // the child writes why execve failed; one that worked closes it
  if (pipe2(both, O_CLOEXEC) != 0) return failed(errno);
  Fd heard(both[0]), low(both[1]);
  Fd told(Above(low.fd));
  low.Shut();
  if (told.fd < 0) return failed(errno);

  const pid_t pid = fork();
  if (pid == 0) {  // the child: only async-signal-safe calls until execve
    if (launch.own_group) setpgid(0, 0);
    for (int i = 0; i < 3; ++i) dup2(ends[i].fd, i);
    execve(argv[0], argv.data(), envp.data());
    const int why = errno;
    (void)!write(told.fd, &why, sizeof why);
    _exit(127);
  }
  if (pid < 0) return failed(errno);
  told.Shut();
  int why = 0;
  ssize_t n;
  while ((n = ::read(heard.fd, &why, sizeof why)) < 0 && errno == EINTR) {
  }
  if (n == static_cast<ssize_t>(sizeof why)) {
    waitpid(pid, nullptr, 0);
    return failed(why);
  }
  return std::unique_ptr<Process>(new Process(pid, launch.own_group));
}

Process::~Process() {
  if (WaitExit(0)) return;
  Signal(SIGKILL);
  WaitExit(-1);
}

bool Process::WaitExit(std::int64_t ms) {
  const Clock::time_point end =
      Clock::now() + std::chrono::milliseconds(ms < 0 ? 0 : ms);
  while (!reaped_) {
    const pid_t r = waitpid(pid_, &status_, ms < 0 ? 0 : WNOHANG);
    if (r == pid_ || (r < 0 && errno != EINTR)) {
      reaped_ = true;
    } else if (ms >= 0 && Clock::now() >= end) {
      return false;
    } else if (r == 0) {
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
  }
  return true;
}

void Process::Signal(int number) {
  if (!reaped_) kill(ownGroup_ ? -pid_ : pid_, number);
}

std::string Process::ExitText() const {
  if (WIFSIGNALED(status_)) {
    return "crashed (signal " + std::to_string(WTERMSIG(status_)) + ")";
  }
  return "exited unexpectedly (code " + std::to_string(WEXITSTATUS(status_)) +
         ")";
}

int Process::ExitCode() const {
  return WIFEXITED(status_) ? WEXITSTATUS(status_) : -1;
}

std::string FindProgram(const std::string& name) {
  const char* path = std::getenv("PATH");
  std::stringstream folders(path ? path : "/usr/local/bin:/usr/bin:/bin");
  for (std::string folder; std::getline(folders, folder, ':');) {
    const std::string file = (folder.empty() ? "." : folder) + "/" + name;
    struct stat st{};
    if (stat(file.c_str(), &st) == 0 && S_ISREG(st.st_mode) &&
        access(file.c_str(), X_OK) == 0) {
      return file;
    }
  }
  return "";
}

bool Lines::Read(int fd) {
  char chunk[65536];
  for (;;) {
    const ssize_t n = ::read(fd, chunk, sizeof chunk);
    if (n > 0) {
      text_.append(chunk, static_cast<size_t>(n));
    } else if (n == 0) {
      return false;
    } else if (errno != EINTR) {
      return errno == EAGAIN || errno == EWOULDBLOCK;
    }
  }
}

std::optional<std::string> Lines::Next() {
  const size_t end = text_.find('\n');
  if (end == std::string::npos) return std::nullopt;
  std::string line = text_.substr(0, end);
  text_.erase(0, end + 1);
  return line;
}

std::string Lines::Rest() { return std::exchange(text_, {}); }

}  // namespace gps::os
