// environment.cc – see environment.h.
// SPDX-License-Identifier: MIT
#include "doc/environment/environment.h"

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "model/catalog/catalog.h"
#include "os/packages/packages.h"
#include "os/toolchain/toolchain.h"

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

std::vector<Lack> Lacking(const std::vector<model::FactoryEntry>& installed,
                          bool can_build) {
  constexpr struct {
    const char *element, *purpose;
  } kUsual[] = {
      {"videoconvert", "test pictures, converters and sound"},
      {"rtspsrc", "cameras, network streams, MP4 and Matroska files"},
      {"h265parse", "H.265, HLS, SRT and WebRTC"},
      {"x264enc", "making H.264 video"},
      {"avdec_h264", "opening almost every video and sound file"},
      {"ximagesink", "video in a window, and text over it"},
      {"glimagesink", "drawing with the graphics card"},
      {"alsasink", "sound cards"},
  };
  std::vector<std::string> names;
  names.reserve(installed.size());
  for (const model::FactoryEntry& f : installed) names.push_back(f.factory);
  std::vector<Lack> lacking;
  for (const auto& [element, purpose] : kUsual) {
    for (os::Absent& part : os::NotInstalled({element}, names)) {
      lacking.push_back({purpose, std::move(part)});
    }
  }
  if (!can_build) {
    os::Absent tools;
    tools.text = "A C++ compiler, CMake or GStreamer's headers are missing.";
    tools.command = os::kInstallTools;
    lacking.push_back(
        {"building elements of your own, and exporting a pipeline",
         std::move(tools)});
  }
  return lacking;
}

std::string InstallCommand(const std::vector<Lack>& lacking) {
  std::vector<os::Absent> parts;
  parts.reserve(lacking.size());
  for (const Lack& lack : lacking) parts.push_back(lack.part);
  return os::InstallCommand(parts);
}

}  // namespace gps::doc
