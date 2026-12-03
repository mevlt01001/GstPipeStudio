// templatepath.h – the template folders the environment lists for the programs and the GStreamer plugin.
#pragma once

#include <cstdlib>
#include <string>
#include <vector>

namespace gps {

// The template folders GPS_TEMPLATE_PATH lists (':' between), where conf::load looks after a conf's own templates/.
inline std::vector<std::string> templatePath() {
    std::vector<std::string> folders;
    if (const char* list = std::getenv("GPS_TEMPLATE_PATH")) {
        std::string dir;
        for (const char* c = list;; ++c) {
            if (*c == ':' || *c == '\0') {
                if (!dir.empty()) folders.push_back(dir);
                dir.clear();
                if (*c == '\0') break;
            } else {
                dir += *c;
            }
        }
    }
    return folders;
}

}  // namespace gps
