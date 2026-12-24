// process.h – one child process: found, started, waited for, ended.
// Secret: fork and execve, the child's environment and file descriptors, how a
// program that cannot start says so, reaping. What is said to a child and when
// it must end is its user's (engine.supervisor, os.toolchain).
// SPDX-License-Identifier: MIT
#ifndef GPS_OS_PROCESS_PROCESS_H_
#define GPS_OS_PROCESS_PROCESS_H_

#include <sys/types.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace gps::os {

using Env =
    std::vector<std::pair<std::string, std::string>>;  // variables set over the
                                                       // inherited environment

struct Launch {
  std::vector<std::string> argv;  // argv[0]: the program's path
  Env env;
  int in = -1, out = -1,
      err = -1;  // what the child gets as fd 0, 1 and 2; -1 = /dev/null. They
                 // stay the caller's to close
  bool own_group = false;  // a process group of its own: Signal() and the
                           // destructor reach its children too
};

class Process {
 public:
  // Returns once the program runs; the string says why it could not.
  static std::variant<std::unique_ptr<Process>, std::string> Start(
      const Launch& launch);
  ~Process();  // ends it with SIGKILL if it still runs; always reaped
  Process(const Process&) = delete;
  Process& operator=(const Process&) = delete;

  bool WaitExit(std::int64_t ms);  // true: it has ended; waits at most ms, -1 =
                                   // as long as it takes
  void Signal(int number);         // nothing once it has ended
  // How it ended: "crashed (signal 11)", "exited unexpectedly (code 1)". After
  // WaitExit() said true.
  std::string ExitText() const;
  int ExitCode() const;  // -1 when a signal ended it

 private:
  Process(pid_t pid, bool own_group) : pid_(pid), ownGroup_(own_group) {}

  pid_t pid_;
  bool ownGroup_;
  int status_ = 0;
  bool reaped_ = false;
};

// The program's path by its name in PATH, "" when there is none.
std::string FindProgram(const std::string& name);

// Whole lines out of a non-blocking file descriptor.
class Lines {
 public:
  bool Read(int fd);  // takes what there is now; false at the end of the input
  std::optional<std::string>
  Next();              // the next whole line, without its newline
  std::string Rest();  // takes the last line that had no newline

 private:
  std::string text_;
};

}  // namespace gps::os

#endif  // GPS_OS_PROCESS_PROCESS_H_
