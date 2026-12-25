// value.h – writes a property from text, but only a text that really is a value
// of that property; reads caps as values.
// Secret: text <-> typed value: GType names, ranges, what GStreamer would
// otherwise accept silently (volume=5 ignored, -5 on an unsigned turned into
// 4294967291, "" turned into 0).
// SPDX-License-Identifier: MIT
#ifndef GPS_GST_VALUE_VALUE_H_
#define GPS_GST_VALUE_VALUE_H_

#include <map>
#include <optional>
#include <string>
#include <vector>

#include <gst/gst.h>

#include "model/caps/caps.h"
#include "model/catalog/catalog.h"
#include "model/padkey/padkey.h"

namespace gps::gst {

// nullopt when written; otherwise "<label>: '<text>' is not valid, <reason>"
// and the object is untouched. label is the name shown for the property:
// "src.num-buffers", or "mix.sink_%u::xpos" for a pad property.
std::optional<std::string> SetProperty(GObject* object,
                                       const std::string& property,
                                       const std::string& text,
                                       const std::string& label);

// The property's value now as text SetProperty takes back; nullopt when there
// is no such property to read.
std::optional<std::string> PropertyText(GObject* object,
                                        const std::string& property);

model::PadPresence PresenceOf(GstPadPresence presence);

// The template a pad came from. Some elements make a pad and do not say from
// which (autovideosrc, input-selector, oggdemux): it is then the template with
// the pad's name, or the Sometimes template that gives such names; without one
// the pad counts as a Sometimes pad named after itself.
struct PadOrigin {
  std::string template_name;
  model::PadPresence presence;
};
PadOrigin pad_origin(GstPad* pad);

// Those of names that somebody wrote on the element or pad, as they are now;
// one that cannot be read back keeps the text it was written with, one that is
// no text (another element) joins warnings.
std::map<std::string, std::string> WrittenProperties(
    GObject* object, const std::map<std::string, std::string>& written,
    std::vector<std::string>& warnings);

// What a pad has that fresh, one just made the same way, has not: the
// properties that can be written again and differ.
std::map<std::string, std::string> ChangedProperties(GstPad* pad,
                                                     GstPad* fresh);

// A property spec as plain values: kind, type name, range, default, enum and
// flag values, flags.
model::PropertyInfo Describe(GParamSpec* spec);

// A new property spec named name with the target's type, range, default and
// mutability (boolean, numbers, string, enum, flags); anything else, a missing
// target or a read-only one becomes a string with no default. blurb is put
// before the target's own blurb.
GParamSpec* CloneSpec(const std::string& name, const std::string& blurb,
                      GParamSpec* target);

// Each structure of caps with its features and fields; empty for nullptr, ANY
// and EMPTY caps.
std::vector<model::CapsStructure> Structures(const GstCaps* caps);

}  // namespace gps::gst

#endif  // GPS_GST_VALUE_VALUE_H_
