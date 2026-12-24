// lock_test.cc – os.lock: one has it at a time, and the end of a program gives
// it back.
// SPDX-License-Identifier: MIT
#include "os/lock/lock.h"

#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <array>
#include <cstdio>
#include <optional>
#include <string>

#include "os/files/files.h"
#include "testing/check.h"

using gps::os::Lock;

int main() {
  const gps::os::TempFolder tmp("gps-lock");
  const std::string path = tmp.path() + "/a.lock";

  std::puts("-- one at a time");
  GPS_CHECK(!Lock::Held(path) && !gps::os::Exists(path));
  std::optional<Lock> first = Lock::Take(path);
  GPS_CHECK(first && Lock::Held(path) && !Lock::Take(path));
  first.reset();
  GPS_CHECK(!Lock::Held(path) && Lock::Take(path));

  std::puts("-- not where no file can be made");
  GPS_CHECK(!Lock::Take(tmp.path() + "/none/a.lock"));

  std::puts("-- a program that is killed gives it back");
  std::array<int, 2> told{};
  GPS_CHECK(pipe(told.data()) == 0);
  const pid_t other = fork();
  if (other == 0) {
    const std::optional<Lock> held = Lock::Take(path);
    const char say = held ? 'y' : 'n';
    if (write(told[1], &say, 1) != 1) _exit(1);
    pause();
    _exit(0);
  }
  char said = 0;
  GPS_CHECK(read(told[0], &said, 1) == 1 && said == 'y');
  GPS_CHECK(Lock::Held(path) && !Lock::Take(path));
  kill(other, SIGKILL);
  waitpid(other, nullptr, 0);
  GPS_CHECK(!Lock::Held(path) && Lock::Take(path));
  return gps::testing::Finish("lock_test");
}
