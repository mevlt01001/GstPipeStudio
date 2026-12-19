// versions.h – the earlier versions of a file, kept beside it: what a save
// went over.
// Secret (C25, version history): where they are kept
// (<folder>/.gpsstudio/history/<file name>/<when>-<n>.conf, v2's place), how a
// version is named (the UTC time it was replaced, which sorts), how many are
// kept (the newest kKept), and that nothing is kept when the file is not there
// yet or holds what replaces it. v2 kept them for projects and library
// templates; so does v3.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_DOC_VERSIONS_VERSIONS_H_
#define GPS_V3_DOC_VERSIONS_VERSIONS_H_

#include <optional>
#include <string>
#include <vector>

namespace gps::doc {

inline constexpr int kVersionsKept = 50;

struct Version {
  std::string saved;  // when it was replaced: 2026-12-19T15:04:05.123Z
  std::string path;   // the kept copy
};

// The file as it is, kept before replacement goes over it. Why it could not
// be kept, or nullopt (kept, or nothing to keep).
std::optional<std::string> KeepVersion(const std::string& file,
                                       const std::string& replacement);
std::vector<Version> Versions(const std::string& file);  // newest first

}  // namespace gps::doc

#endif  // GPS_V3_DOC_VERSIONS_VERSIONS_H_
