// environment.cc – see environment.h.
// SPDX-License-Identifier: MIT
#include "doc/environment/environment.h"

#include <string>
#include <string_view>

#include "model/catalog/catalog.h"

namespace gps::doc {

Readiness Check(std::string_view init_error,
                const model::VersionInfo& version) {
  if (!init_error.empty()) {
    return {false, "GStreamer cannot start: " + std::string(init_error)};
  }
  const auto& gst = version.gstreamer;
  if (gst.version.empty()) {
    return {false, "GStreamer did not tell its version"};
  }
  const std::string needed = std::to_string(kMinGst.major) + "." +
                             std::to_string(kMinGst.minor) + " or newer";
  if (gst.major < kMinGst.major ||
      (gst.major == kMinGst.major && gst.minor < kMinGst.minor)) {
    return {false, "GStreamer " + gst.version + " is too old: " + needed +
                       " is needed"};
  }
  std::string text = "GStreamer " + gst.version;
  if (version.nvidia.present) {
    text += " · NVIDIA elements: " + std::to_string(version.nvidia.elements);
  }
  return {true, text};
}

}  // namespace gps::doc
