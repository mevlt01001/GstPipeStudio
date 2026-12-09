// files.cpp – see files.h.
#include "os/files/files.h"

#include <fstream>
#include <sstream>

namespace gps::os {

std::optional<std::string> readFile(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return std::nullopt;
    std::stringstream text;
    text << file.rdbuf();
    if (file.bad()) return std::nullopt;
    return text.str();
}

}  // namespace gps::os
