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
  std::string factory, klass, longName, plugin;
  int rank = 0;
  bool isSource = false,
       isSink = false;  // no sink template; sink templates and no src template
  bool hasAlwaysSrc = false, hasAlwaysSink = false;
  bool hasSometimesSrc = false, hasSometimesSink = false;
  bool hasRequestSrc = false, hasRequestSink = false;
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
  std::string typeName;  // opaque: the value's type name, written by gst.value
  std::string defaultValue, min,
      max;  // as text; min and max only for numbers and fractions
  std::vector<EnumValue> enumValues;  // enum and flags
  bool readable = false, writable = false, construct = false,
       constructOnly = false, deprecated = false;
  bool mutableReady = false, mutablePaused = false, mutablePlaying = false;
};

struct PadTemplateInfo {
  std::string name;
  bool isSrc = false;
  PadPresence presence = PadPresence::Always;
  std::string caps;
  std::vector<CapsStructure> structures;
  std::vector<PropertyInfo>
      padProperties;  // of the template's pad type (compositor's sink_%u: xpos,
                      // alpha, ...)
};

struct FactoryInfo {
  FactoryEntry entry;
  std::string description, author;
  std::vector<PadTemplateInfo> padTemplates;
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
