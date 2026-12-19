// machine_test.cc – os.machine: what this computer says about itself.
// SPDX-License-Identifier: MIT
#include "os/machine/machine.h"

#include <cstdio>

#include "testing/check.h"

int main() {
  std::puts("-- this computer");
  const gps::os::Machine m = gps::os::ReadMachine();
  GPS_CHECK(!m.system.empty() && !m.arch.empty() && !m.user.empty() &&
            !m.host.empty());
  GPS_CHECK(m.driver.find(' ') == std::string::npos);  // a version, or ""
  return gps::testing::Finish("machine_test");
}
