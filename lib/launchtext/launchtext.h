// launchtext.h – a gst-launch command as text: recognised among other text, and cleaned into a pipeline description.
#pragma once

#include <string>

namespace gps {

// Strips shell continuations, leading env vars, "gst-launch[-1.0]" and its CLI flags into a clean pipeline string.
std::string normalizeLaunchText(const std::string& text);
// True when text looks like a gst-launch command or pipeline description (and not a .conf file).
bool looksLikeLaunchText(const std::string& text);

}  // namespace gps
