// log.h – where engine text lines go: one function, no GStreamer header.
#pragma once

#include <functional>
#include <string>

namespace gps::gst {

using LogFn = std::function<void(const std::string&)>;

}  // namespace gps::gst
