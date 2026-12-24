// versions.cc – see versions.h.
// SPDX-License-Identifier: MIT
#include "doc/versions/versions.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <ctime>
#include <optional>
#include <string>
#include <vector>

#include "os/files/files.h"

namespace gps::doc {
namespace {

constexpr const char* kSuffix = ".conf";

std::string FolderFor(const std::string& file) {
  const std::size_t slash = file.rfind('/');
  return os::FolderOf(file) + "/.gpsstudio/history/" + file.substr(slash + 1);
}

// The time as a file name: 2026-12-19T15-04-05.123Z (no ':' in a name); a
// count follows it.
std::string Now() {
  const auto now = std::chrono::system_clock::now();
  const std::time_t seconds = std::chrono::system_clock::to_time_t(now);
  const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                      now.time_since_epoch())
                      .count() %
                  1000;
  std::tm utc{};
  gmtime_r(&seconds, &utc);
  char text[80];
  std::snprintf(text, sizeof text, "%04d-%02d-%02dT%02d-%02d-%02d.%03dZ",
                utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday, utc.tm_hour,
                utc.tm_min, utc.tm_sec, static_cast<int>(ms));
  return text;
}

}  // namespace

std::optional<std::string> KeepVersion(const std::string& file,
                                       const std::string& replacement) {
  const std::optional<std::string> now = os::ReadFile(file);
  if (!now || *now == replacement) return std::nullopt;
  const std::string folder = FolderFor(file);
  const std::string when = Now();
  std::string name;
  for (int n = 0; name.empty() || os::Exists(folder + "/" + name + kSuffix);
       ++n) {  // two saves in one millisecond: -000, -001, which sort
    char count[16];
    std::snprintf(count, sizeof count, "-%03d", n);
    name = when + count;
  }
  if (auto why = os::WriteFileAtomic(folder + "/" + name + kSuffix, *now)) {
    return why;
  }
  std::vector<std::string> all = os::FilesIn(folder, kSuffix);  // oldest first
  for (std::size_t i = 0; i + kVersionsKept < all.size(); ++i) {
    os::Remove(all[i]);
  }
  return std::nullopt;
}

std::vector<Version> Versions(const std::string& file) {
  std::vector<Version> out;
  for (const std::string& path : os::FilesIn(FolderFor(file), kSuffix)) {
    std::string saved = path.substr(path.rfind('/') + 1);
    saved.resize(saved.rfind('-'));  // its count goes
    // the time's '-' between hours, minutes and seconds read as ':'
    if (saved.size() >= 19 && saved[10] == 'T') {
      saved[13] = ':';
      saved[16] = ':';
    }
    out.push_back({saved, path});
  }
  std::reverse(out.begin(), out.end());
  return out;
}

}  // namespace gps::doc
