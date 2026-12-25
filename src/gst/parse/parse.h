// parse.h – a pipeline description (gst-launch) as a plan.
// Secret: how GStreamer's parser builds a description, and how what it built is
// read back. gst_init must have been called. Does not decide whether the plan
// is sound: model::check does.
// SPDX-License-Identifier: MIT
#ifndef GPS_GST_PARSE_PARSE_H_
#define GPS_GST_PARSE_PARSE_H_

#include <cstdint>
#include <functional>
#include <string>
#include <variant>

#include "model/plan/plan.h"

namespace gps::gst {

// probe_ms > 0 plays a pipeline with Sometimes pads for at most that long, so
// that these pads are there; what goes wrong then is a warning, and a pad that
// did not come is the one the text means. It writes no file, sends nothing and
// opens no window meanwhile. Its properties are those the text names. With an
// element that is not installed here (Imported::not_installed), or a link that
// GStreamer refuses, the plan is what the text says. The string says why it is
// no pipeline. stop, asked while it plays, ends that.
std::variant<model::Imported, std::string> ParseLaunch(
    const std::string& text, std::int64_t probe_ms,
    const std::function<bool()>& stop = {});

}  // namespace gps::gst

#endif  // GPS_GST_PARSE_PARSE_H_
