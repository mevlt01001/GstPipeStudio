// machine.cc – see machine.h.
// SPDX-License-Identifier: MIT
#include "os/machine/machine.h"

#include <pwd.h>
#include <sys/utsname.h>
#include <unistd.h>

#include <cstddef>
#include <string>

#include "os/files/files.h"

namespace gps::os {
namespace {

// The value of key="value" or key=value in os-release's text.
std::string Field(const std::string& text, const std::string& key) {
  std::size_t at = 0;
  while ((at = text.find(key + "=", at)) != std::string::npos) {
    if (at == 0 || text[at - 1] == '\n') break;
    ++at;
  }
  if (at == std::string::npos) return "";
  std::string value = text.substr(at + key.size() + 1);
  value = value.substr(0, value.find('\n'));
  if (value.size() >= 2 && value.front() == '"' && value.back() == '"') {
    value = value.substr(1, value.size() - 2);
  }
  return value;
}

// "NVRM version: NVIDIA UNIX x86_64 Kernel Module  535.183.01  Sun ..."
std::string Driver(const std::string& text) {
  const std::size_t module = text.find("Kernel Module");
  if (module == std::string::npos) return "";
  const std::size_t from = text.find_first_not_of(' ', module + 13);
  if (from == std::string::npos) return "";
  return text.substr(from, text.find(' ', from) - from);
}

}  // namespace

Machine ReadMachine() {
  Machine m;
  utsname uts{};
  if (uname(&uts) == 0) {
    m.arch = uts.machine;
    m.system = std::string(uts.sysname) + " " + uts.release;
  }
  if (const auto release = ReadFile("/etc/os-release")) {
    const std::string pretty = Field(*release, "PRETTY_NAME");
    if (!pretty.empty()) m.system = pretty;
  }
  m.driver = Driver(ReadFile("/proc/driver/nvidia/version").value_or(""));
  if (const passwd* user = getpwuid(getuid())) m.user = user->pw_name;
  char host[256] = {};
  if (gethostname(host, sizeof host - 1) == 0) m.host = host;
  return m;
}

}  // namespace gps::os
