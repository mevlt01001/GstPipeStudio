// catalog.h – what the registry tells about element factories, as plain values.
// Secret (C46): how factory information is shown to the rest of v3 (entries,
// pad templates, properties, the registry's summary). Filled by gst.registry;
// nobody outside gst.* sees GStreamer for it.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_MODEL_CATALOG_CATALOG_H_
#define GPS_V3_MODEL_CATALOG_CATALOG_H_

#include <string>
#include <vector>

#include "model/caps/caps.h"
#include "model/padkey/padkey.h"

namespace gps::model {

// One factory, as listed.
struct FactoryEntry {
  std::string factory, klass, long_name, plugin;
  int rank = 0;
  bool is_source = false,
       is_sink = false;  // no sink template; sink templates and no src template
  bool has_always_src = false, has_always_sink = false;
  bool has_sometimes_src = false, has_sometimes_sink = false;
  bool has_request_src = false, has_request_sink = false;
  bool nvidia = false;  // a display badge (nvidia.badge); nothing behaves
                        // differently because of it
};

struct EnumValue {
  std::string nick, name, value;
};

struct PropertyInfo {
  std::string name, nick, blurb;
  std::string
      kind;  // boolean|int|uint|int64|uint64|float|double|string|enum|flags|caps|fraction|object|boxed|pointer|other
  std::string type_name;  // opaque: the value's type name, written by gst.value
  std::string default_value, min,
      max;  // as text; min and max only for numbers and fractions
  std::vector<EnumValue> enum_values;  // enum and flags
  bool readable = false, writable = false, construct = false,
       construct_only = false, deprecated = false;
  bool mutable_ready = false, mutable_paused = false, mutable_playing = false;
};

struct PadTemplateInfo {
  std::string name;
  bool is_src = false;
  PadPresence presence = PadPresence::kAlways;
  std::string caps;
  std::vector<CapsStructure> structures;
  std::vector<PropertyInfo>
      pad_properties;  // of the template's pad type (compositor's sink_%u:
                       // xpos, alpha, ...)
};

struct FactoryInfo {
  FactoryEntry entry;
  std::string description, author;
  std::vector<PadTemplateInfo> pad_templates;
  std::vector<PropertyInfo>
      properties;  // sorted by name; GObject's, GstObject's and GstPad's own
                   // left out
};

// The registry at one look.
struct VersionInfo {
  struct Gst {
    std::string version;
    int major = 0, minor = 0, micro = 0;
  } gstreamer;
  struct Nvidia {
    bool present = false;
    int elements = 0;
  } nvidia;
  struct Plugins {
    int count = 0, elements = 0;
  } plugins;
};

}  // namespace gps::model

#endif  // GPS_V3_MODEL_CATALOG_CATALOG_H_
