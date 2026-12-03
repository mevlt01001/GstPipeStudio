// nativeinfo.h – a GObject property spec and a GstCaps as the catalog's plain structs (catalog.h): what the registry
// answers (gps-inspect) and what a built pipeline reports read the same way.
#pragma once

#include <vector>

#include <gst/gst.h>

#include "catalog.h"

namespace gps {

// One property of a GObject class, as the GUI wants to see it.
PropertyInfo describeProperty(GParamSpec* spec);
// Structures of caps that GStreamer already parsed.
std::vector<StructureInfo> structuresOf(const GstCaps* caps);

}  // namespace gps
