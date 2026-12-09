// caps.h – a caps structure as plain values: what a pad can carry, readable without GStreamer.
// Secret (C41): how a caps structure is shown to the rest of v3. GType names and caps syntax are not in it: a field's
// type is opaque text that only gst.value writes and reads.
#pragma once

#include <string>
#include <vector>

namespace gps::model {

struct CapsField {
    std::string name;
    std::string type;                 // opaque: the value's type name, or that of the list or range items
    std::string kind;                 // fixed | list | range
    std::vector<std::string> values;  // fixed: one; list: each; range: min, max [, step]
};

struct CapsStructure {
    std::string media;                  // "video/x-raw"
    std::vector<std::string> features;  // "memory:NVMM"; empty for system memory; "ANY"
    std::vector<CapsField> fields;
};

// Caps text as GStreamer reads it back, and its structures.
struct ParsedCaps {
    std::string text;  // normalized: "video/x-raw, width=(int)640"
    std::vector<CapsStructure> structures;
};

}  // namespace gps::model
