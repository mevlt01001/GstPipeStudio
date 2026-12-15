// launchtext.h – a gst-launch command as a person pastes it: recognised, and
// cleaned into a pipeline description. Secret (C5a): what surrounds the
// description: continued lines, VAR=value, the command's name and flags. No
// GStreamer.
#pragma once

#include <string>

namespace gps::doc {

// The pipeline description alone; "" when nothing is left.
std::string normalizeLaunch(const std::string& text);
// True for a gst-launch command or a pipeline description, false for a .conf
// file or any other text.
bool looksLikeLaunch(const std::string& text);

}  // namespace gps::doc
