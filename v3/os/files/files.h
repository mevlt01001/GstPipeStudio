// files.h – reading files whole, and the names and paths files are found by.
// Secret (C9): how files are read and named (atomic writing and temp folders join when a step needs them).
#pragma once

#include <optional>
#include <string>
#include <vector>

namespace gps::os {

// The file's bytes; nullopt when it cannot be read (missing, a folder, no permission).
std::optional<std::string> readFile(const std::string& path);
// A name made safe for a file name: every character outside [A-Za-z0-9_.-] becomes '_'.
std::string safeName(const std::string& name);
// The folder a path is in: "a/b.conf" -> "a", "b.conf" -> ".".
std::string folderOf(const std::string& path);
// A search path "a:b::c" as its folders, empty parts left out (GPS_TEMPLATE_PATH, GPS_PIPELINE_PATH).
std::vector<std::string> pathList(const std::string& text);

}  // namespace gps::os
