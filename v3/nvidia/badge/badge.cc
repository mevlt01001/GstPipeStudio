// badge.cc – see badge.h. The rule is v2 gstreamer/inspect/inspector.cpp's.
// SPDX-License-Identifier: MIT
#include "nvidia/badge/badge.h"

namespace gps::nvidia {
namespace {

bool startsWith(const std::string& text, const char* prefix) {
  return text.rfind(prefix, 0) == 0;
}

bool nvidiaName(const std::string& name) {
  return startsWith(name, "nv") || startsWith(name, "deepstream");
}

}  // namespace

bool badge(const std::string& plugin, const std::string& factory) {
  return nvidiaName(plugin) || nvidiaName(factory);
}

}  // namespace gps::nvidia
