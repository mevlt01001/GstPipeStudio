// files.h – reading files whole.
// Secret (C9): how files are read (and, from step 2c on, written atomically, named safely, held in temp folders).
#pragma once

#include <optional>
#include <string>

namespace gps::os {

// The file's bytes; nullopt when it cannot be read (missing, a folder, no permission).
std::optional<std::string> readFile(const std::string& path);

}  // namespace gps::os
