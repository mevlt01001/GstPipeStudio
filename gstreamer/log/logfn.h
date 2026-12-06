// logfn.h – callback signature for engine diagnostic log lines.
#pragma once

#include <functional>
#include <string>

namespace gps {

using LogFn = std::function<void(const std::string& line)>;

}  // namespace gps
