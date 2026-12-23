// machine.h – what the computer is: its system, its processor, its NVIDIA
// driver, who uses it.
// Secret (C36): where each is read (/etc/os-release, uname, the driver's
// /proc file, the password database, the host name). Read at every call: only
// a gate calls it.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_OS_MACHINE_MACHINE_H_
#define GPS_V3_OS_MACHINE_MACHINE_H_

#include <string>

namespace gps::os {

struct Machine {
  std::string system;  // "Ubuntu 22.04.5 LTS"; the kernel's name otherwise
  std::string arch;    // "x86_64"
  std::string driver;  // the NVIDIA driver's version; "" without one
  std::string user, host;
};

Machine ReadMachine();

}  // namespace gps::os

#endif  // GPS_V3_OS_MACHINE_MACHINE_H_
