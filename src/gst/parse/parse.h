// parse.h – a pipeline description (gst-launch) as a plan.
// Secret: how GStreamer's parser builds a description, and how what it built is
// read back. gst_init must have been called. Does not decide whether the plan
// is sound: model::check does.
// SPDX-License-Identifier: MIT
#ifndef GPS_GST_PARSE_PARSE_H_
#define GPS_GST_PARSE_PARSE_H_

#include <cstdint>
#include <string>
#include <variant>
#include <vector>

#include "model/plan/plan.h"
#include "os/packages/packages.h"

namespace gps::gst {

// probe_ms > 0 plays a pipeline with Sometimes pads for at most that long, so
// that the links they bring are there; what goes wrong then is a warning. It
// writes no file, sends nothing and opens no window meanwhile. The string says
// why the description is no pipeline.
std::variant<model::Imported, std::string> ParseLaunch(const std::string& text,
                                                       std::int64_t probe_ms);

// The elements the description names that are not installed: then it is no
// pipeline for GStreamer.
std::vector<os::Absent> NotInstalledIn(const std::string& text);

}  // namespace gps::gst

#endif  // GPS_GST_PARSE_PARSE_H_
