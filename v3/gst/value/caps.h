// caps.h – caps text read, without a GStreamer type in sight (engine code includes this, never value.h).
// Part of gst.value (C2): caps text <-> values.
#pragma once

#include <string>
#include <variant>

#include "model/caps/caps.h"

namespace gps::gst {

// The text as GStreamer reads it; the string says why it cannot be read.
std::variant<model::ParsedCaps, std::string> parseCaps(const std::string& text);

}  // namespace gps::gst
