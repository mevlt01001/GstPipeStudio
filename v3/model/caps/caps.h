// caps.h – a caps structure as plain values: what a pad can carry, readable
// without GStreamer. Secret (C41): how a caps structure is shown to the rest of
// v3. GType names and caps syntax are not in it: a field's type is opaque text
// that only gst.value writes and reads.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_MODEL_CAPS_CAPS_H_
#define GPS_V3_MODEL_CAPS_CAPS_H_

#include <algorithm>
#include <string>
#include <vector>

namespace gps::model {

struct CapsField {
  std::string name;
  std::string type;  // opaque: the value's type name, or that of the list or
                     // range items
  std::string kind;  // fixed | list | range
  std::vector<std::string>
      values;  // fixed: one; list: each; range: min, max [, step]
};

struct CapsStructure {
  std::string media;  // "video/x-raw"
  std::vector<std::string>
      features;  // "memory:NVMM"; empty for system memory; "ANY"
  std::vector<CapsField> fields;
};

// Caps text as GStreamer reads it back, and its structures.
struct ParsedCaps {
  std::string text;  // normalized: "video/x-raw, width=(int)640"
  std::vector<CapsStructure> structures;
};

// False when nothing can be what both lists describe, told by the media types
// and features alone; an empty list is anything.
inline bool mayMeet(const std::vector<CapsStructure>& a,
                    const std::vector<CapsStructure>& b) {
  const auto meet = [](const CapsStructure& x, const CapsStructure& y) {
    const auto any = [](const CapsStructure& s) {
      return s.features == std::vector<std::string>{"ANY"};
    };
    return x.media == y.media && (any(x) || any(y) || x.features == y.features);
  };
  return a.empty() || b.empty() ||
         std::any_of(a.begin(), a.end(), [&](const auto& x) {
           return std::any_of(b.begin(), b.end(),
                              [&](const auto& y) { return meet(x, y); });
         });
}

}  // namespace gps::model

#endif  // GPS_V3_MODEL_CAPS_CAPS_H_
