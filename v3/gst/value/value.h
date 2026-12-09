// value.h – writes a property from text, but only a text that really is a value of that property; reads caps as values.
// Secret (C2): text <-> typed value: GType names, ranges, what GStreamer would otherwise accept silently
// (volume=5 ignored, -5 on an unsigned turned into 4294967291, "" turned into 0).
#pragma once

#include <optional>
#include <string>
#include <vector>

#include <gst/gst.h>

#include "model/caps/caps.h"
#include "model/catalog/catalog.h"
#include "model/padkey/padkey.h"

namespace gps::gst {

// nullopt when written; otherwise "<label>: '<text>' is not valid, <reason>" and the object is untouched.
// label is the name shown for the property: "src.num-buffers", or "mix.sink_%u::xpos" for a pad property.
std::optional<std::string> setProperty(GObject* object, const std::string& property, const std::string& text,
                                       const std::string& label);

model::PadPresence presenceOf(GstPadPresence presence);

// A property spec as plain values: kind, type name, range, default, enum and flag values, flags.
model::PropertyInfo describe(GParamSpec* spec);

// A new property spec named name with the target's type, range, default and mutability (boolean, numbers, string,
// enum, flags); anything else, a missing target or a read-only one becomes a string with no default.
// blurb is put before the target's own blurb. v2 gstgpsconf.cpp cloneSpec.
GParamSpec* cloneSpec(const std::string& name, const std::string& blurb, GParamSpec* target);

// Each structure of caps with its features and fields; empty for nullptr, ANY and EMPTY caps.
std::vector<model::CapsStructure> structures(const GstCaps* caps);

}  // namespace gps::gst
