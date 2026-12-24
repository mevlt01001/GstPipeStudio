// lock.h – a file that one running program at a time has for itself.
// Secret: how the system keeps it, and that it lets go of it when the program
// ends, however that happens.
// SPDX-License-Identifier: MIT
#ifndef GPS_OS_LOCK_LOCK_H_
#define GPS_OS_LOCK_LOCK_H_

#include <optional>
#include <string>
#include <utility>

namespace gps::os {

class Lock {
 public:
  // The file is made when it is not there. None: another has it, or it cannot
  // be made.
  static std::optional<Lock> Take(const std::string& path);
  // Whether anyone has it, this program included. Makes no file.
  static bool Held(const std::string& path);

  Lock(Lock&& other) noexcept : fd_(std::exchange(other.fd_, -1)) {}
  Lock& operator=(Lock&& other) noexcept {
    std::swap(fd_, other.fd_);
    return *this;
  }
  Lock(const Lock&) = delete;
  Lock& operator=(const Lock&) = delete;
  ~Lock();  // the file stays

 private:
  explicit Lock(int fd) : fd_(fd) {}

  int fd_;
};

}  // namespace gps::os

#endif  // GPS_OS_LOCK_LOCK_H_
