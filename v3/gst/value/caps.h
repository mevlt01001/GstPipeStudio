// caps.h – caps text read, without a GStreamer type in sight (engine code
// includes this, never value.h). Part of gst.value (C2): caps text <-> values.
#pragma once

#include <optional>
#include <string>
#include <variant>

#include "model/caps/caps.h"

namespace gps::gst {

// The text as GStreamer reads it; the string says why it cannot be read.
std::variant<model::ParsedCaps, std::string> parseCaps(const std::string& text);

// Writes one field of the first structure of caps text: a field that exists
// keeps its type, a new one is a string;
// "" removes it. nullopt when written (caps is then GStreamer's normalized
// text); otherwise why, caps untouched.
std::optional<std::string> setCapsField(std::string& caps,
                                        const std::string& field,
                                        const std::string& value);

}  // namespace gps::gst
