// lock.cc – see lock.h.
// SPDX-License-Identifier: MIT
#include "os/lock/lock.h"

#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include <optional>
#include <string>

namespace gps::os {

std::optional<Lock> Lock::Take(const std::string& path) {
  const int fd = open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
  if (fd < 0) return std::nullopt;
  Lock lock(fd);
  if (flock(fd, LOCK_EX | LOCK_NB) != 0) return std::nullopt;
  // Whoever had it may have removed the file between the two: then this is a
  // lock on nothing.
  struct stat mine{};
  struct stat there{};
  if (fstat(fd, &mine) != 0 || stat(path.c_str(), &there) != 0 ||
      mine.st_ino != there.st_ino || mine.st_dev != there.st_dev) {
    return std::nullopt;
  }
  return lock;
}

bool Lock::Held(const std::string& path) {
  const int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
  if (fd < 0) return false;
  const bool free = flock(fd, LOCK_SH | LOCK_NB) == 0;
  close(fd);
  return !free;
}

Lock::~Lock() {
  if (fd_ >= 0) close(fd_);
}

}  // namespace gps::os
