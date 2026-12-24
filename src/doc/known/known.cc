// known.cc – see known.h.
// SPDX-License-Identifier: MIT
#include "doc/known/known.h"

#include <algorithm>
#include <cstddef>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "os/files/files.h"

namespace gps::doc {
namespace {

std::vector<std::string> Lines(const std::string& file) {  // the newest last
  std::istringstream text(os::ReadFile(file).value_or(""));
  std::vector<std::string> lines;
  for (std::string line; std::getline(text, line);) lines.push_back(line);
  return lines;
}

}  // namespace

KnownFiles::KnownFiles(std::string list, std::vector<std::string> folders)
    : list_(std::move(list)), folders_(std::move(folders)) {}

bool KnownFiles::Has(const std::string& path) const {
  if (list_.empty()) return true;
  const auto holds = [&path](const std::string& folder) {
    return !folder.empty() && path.starts_with(folder + "/") &&
           path.find("/../") == std::string::npos;
  };
  return std::ranges::any_of(folders_, holds) ||
         std::ranges::count(Lines(list_), path) > 0;
}

void KnownFiles::Add(const std::string& path) const {
  // A name with a line's end in it would be two names: it is asked about again.
  if (path.empty() || path.find('\n') != std::string::npos || Has(path)) return;
  std::vector<std::string> lines = Lines(list_);
  lines.push_back(path);
  const std::size_t from = lines.size() > kMost ? lines.size() - kMost : 0;
  std::string text;
  for (std::size_t i = from; i < lines.size(); ++i) text += lines[i] + "\n";
  // Not written: it is asked about again, and that is all.
  static_cast<void>(os::WriteFileAtomic(list_, text));
}

}  // namespace gps::doc
