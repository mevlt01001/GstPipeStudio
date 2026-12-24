// examples.cc – see examples.h.
// SPDX-License-Identifier: MIT
#include "doc/examples/examples.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "os/files/files.h"

namespace gps::doc {
namespace {

constexpr const char* kSuffix = ".conf";

// The comment before the pipeline, without its #: a block for each part
// between two lines of nothing.
std::vector<std::vector<std::string>> BlocksOf(std::string_view text) {
  std::vector<std::vector<std::string>> blocks(1);
  while (text.starts_with('#')) {
    const std::size_t end = std::min(text.find('\n'), text.size());
    std::string_view line = text.substr(1, end - 1);
    text.remove_prefix(std::min(end + 1, text.size()));
    while (line.starts_with(' ')) line.remove_prefix(1);
    while (line.ends_with(' ') || line.ends_with('\r')) line.remove_suffix(1);
    if (!line.empty()) {
      blocks.back().emplace_back(line);
    } else if (!blocks.back().empty()) {
      blocks.emplace_back();
    }
  }
  if (blocks.back().empty()) blocks.pop_back();
  return blocks;
}

std::string Joined(const std::vector<std::string>& lines) {
  std::string out;
  for (const std::string& line : lines) {
    if (!out.empty()) out += ' ';
    out += line;
  }
  return out;
}

}  // namespace

Example ExampleOf(const std::string& path, std::string_view text) {
  Example e;
  e.path = path;
  const auto blocks = BlocksOf(text);
  if (blocks.empty()) {
    e.title = path.substr(path.rfind('/') + 1);
    if (e.title.ends_with(kSuffix)) {
      e.title.resize(e.title.size() - std::string_view(kSuffix).size());
    }
    return e;
  }
  e.title = Joined(blocks[0]);
  if (blocks.size() > 1) e.words = Joined(blocks[1]);
  for (std::size_t i = 2; i < blocks.size(); ++i) {
    for (const std::string& line : blocks[i]) {
      const std::size_t colon = line.find(": ");
      if (colon != std::string::npos) {
        e.parameters.push_back({line.substr(0, colon), line.substr(colon + 2)});
      }
    }
  }
  return e;
}

std::vector<Example> Examples(const std::string& folder) {
  std::vector<Example> all;
  for (const std::string& path : os::FilesIn(folder, kSuffix)) {
    if (const auto text = os::ReadFile(path)) {
      all.push_back(ExampleOf(path, *text));
    }
  }
  std::ranges::sort(all, {}, &Example::title);
  return all;
}

}  // namespace gps::doc
