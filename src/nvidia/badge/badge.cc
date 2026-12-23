// badge.cc – see badge.h. The rule is v2 gstreamer/inspect/inspector.cpp's.
// SPDX-License-Identifier: MIT
#include "nvidia/badge/badge.h"

#include <string>

namespace gps::nvidia {
namespace {

bool StartsWith(const std::string& text, const char* prefix) {
  return text.rfind(prefix, 0) == 0;
}

bool NvidiaName(const std::string& name) {
  return StartsWith(name, "nv") || StartsWith(name, "deepstream");
}

}  // namespace

bool Badge(const std::string& plugin, const std::string& factory) {
  return NvidiaName(plugin) || NvidiaName(factory);
}

}  // namespace gps::nvidia
