// value.h – writes a property from text, but only a text that really is a value of that property.
// Secret (C2): text <-> typed value: GType names, ranges, what GStreamer would otherwise accept silently
// (volume=5 ignored, -5 on an unsigned turned into 4294967291, "" turned into 0).
#pragma once

#include <optional>
#include <string>

#include <gst/gst.h>

namespace gps::gst {

// nullopt when written; otherwise "<label>: '<text>' is not valid, <reason>" and the object is untouched.
// label is the name shown for the property: "src.num-buffers", or "mix.sink_%u::xpos" for a pad property.
std::optional<std::string> setProperty(GObject* object, const std::string& property, const std::string& text,
                                       const std::string& label);

}  // namespace gps::gst
