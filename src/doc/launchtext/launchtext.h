// launchtext.h – a gst-launch command as a person pastes it: recognised, and
// cleaned into a pipeline description.
// Secret: what surrounds the description (continued lines, VAR=value, the
// command's name and flags, what follows a | or >), and what a shell and
// gst-launch-1.0 make of its quotes and backslashes before GStreamer's parser
// sees them. No GStreamer.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_LAUNCHTEXT_LAUNCHTEXT_H_
#define GPS_DOC_LAUNCHTEXT_LAUNCHTEXT_H_

#include <string>

namespace gps::doc {

// The pipeline description alone, as GStreamer's parser takes it; "" when
// nothing is left. Text without the command's name is a description already,
// unless its quotes are a shell's ('video/x-raw,width=640', \( ).
std::string NormalizeLaunch(const std::string& text);
// True for a gst-launch command or a pipeline description, false for a .conf
// file or any other text.
bool LooksLikeLaunch(const std::string& text);

}  // namespace gps::doc

#endif  // GPS_DOC_LAUNCHTEXT_LAUNCHTEXT_H_
