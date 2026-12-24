// known.h – which pipeline files may be started here without asking.
// Secret: that it goes by a file's path, not by what is in it (a file one works
// on changes all day), how the paths are kept, and how many. A check starts a
// pipeline's elements: cameras, connections, code of others. So a file that
// came from somewhere else waits until its user has asked for a check once.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_KNOWN_KNOWN_H_
#define GPS_DOC_KNOWN_KNOWN_H_

#include <cstddef>
#include <string>
#include <vector>

namespace gps::doc {

class KnownFiles {
 public:
  static constexpr std::size_t kMost = 2000;  // the oldest go

  // list: the file that keeps them, read each time (two windows share it); "":
  // every file is known. folders: what is in them is known, too.
  explicit KnownFiles(std::string list, std::vector<std::string> folders = {});

  bool Has(const std::string& path) const;
  // Its user made it here, or asked for a check of it.
  void Add(const std::string& path) const;

 private:
  std::string list_;
  std::vector<std::string> folders_;
};

}  // namespace gps::doc

#endif  // GPS_DOC_KNOWN_KNOWN_H_
