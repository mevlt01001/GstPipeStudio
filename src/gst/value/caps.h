// caps.h – caps text read, without a GStreamer type in sight (engine code
// includes this, never value.h). Part of gst.value (C2): caps text <-> values.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_GST_VALUE_CAPS_H_
#define GPS_V3_GST_VALUE_CAPS_H_

#include <optional>
#include <string>
#include <variant>

#include "model/caps/caps.h"

namespace gps::gst {

// The text as GStreamer reads it; the string says why it cannot be read.
std::variant<model::ParsedCaps, std::string> ParseCaps(const std::string& text);

// Writes one field of the first structure of caps text: a field that exists
// keeps its type, a new one is a string;
// "" removes it. nullopt when written (caps is then GStreamer's normalized
// text); otherwise why, caps untouched.
std::optional<std::string> SetCapsField(std::string& caps,
                                        const std::string& field,
                                        const std::string& value);

}  // namespace gps::gst

#endif  // GPS_V3_GST_VALUE_CAPS_H_
