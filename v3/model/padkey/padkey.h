// padkey.h – the name of a pad inside a plan.
// Secret (C40): the naming scheme. A src pad is known by its template and the
// order it came in ("src_%u#0"), because most Request pads ignore the number
// asked for and Sometimes pad names change from run to run; an Always pad is
// known by its name. A sink pad is its name or its Request template
// ("sink_%u"). No other module splits or joins '%', '#' or '.' in pad names.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_MODEL_PADKEY_PADKEY_H_
#define GPS_V3_MODEL_PADKEY_PADKEY_H_

#include <optional>
#include <string>
#include <tuple>
#include <utility>

namespace gps::model {

// How a pad comes to exist; it decides how the pad is named (above).
enum class PadPresence { Always, Sometimes, Request };

struct SrcPadKey {
  std::string element;
  std::string
      templateName;  // the pad's own name when ordinal < 0 (an Always pad)
  int ordinal =
      -1;  // 0, 1, ... in arrival order among the pads of templateName

  bool operator==(const SrcPadKey& o) const {
    return std::tie(element, templateName, ordinal) ==
           std::tie(o.element, o.templateName, o.ordinal);
  }
  bool operator<(const SrcPadKey& o) const {
    return std::tie(element, templateName, ordinal) <
           std::tie(o.element, o.templateName, o.ordinal);
  }
};

struct SinkPadKey {
  std::string element;
  std::string name;  // an Always pad's name or a Request template; a template
                     // takes any number of links

  bool isRequestTemplate() const;
  bool operator==(const SinkPadKey& o) const {
    return std::tie(element, name) == std::tie(o.element, o.name);
  }
  bool operator<(const SinkPadKey& o) const {
    return std::tie(element, name) < std::tie(o.element, o.name);
  }
};

// The pad part as written in a .conf file: "src" or "src_%u#0".
std::string padText(const SrcPadKey& key);
// Reads padText(); nullopt for an empty text.
std::optional<SrcPadKey> srcFromText(const std::string& element,
                                     const std::string& text);
// The key of the pad that arrives as number `ordinal` of `templateName`; an
// Always pad keeps its name.
SrcPadKey srcKeyOf(const std::string& element, const std::string& padName,
                   const std::string& templateName, bool always, int ordinal);
// The key of a sink pad: a Request pad is its template, any other its own name.
SinkPadKey sinkKeyOf(const std::string& element, const std::string& padName,
                     const std::string& templateName, PadPresence presence);

// "dm.audio_%u#0", "mix.sink_%u": how a pad is named in messages.
std::string displayName(const SrcPadKey& key);
// "member.pad" -> {"member", "pad"}: how a link or expose names a member inside
// a template reference.
std::optional<std::pair<std::string, std::string>> splitMember(
    const std::string& text);
std::string displayName(const SinkPadKey& key);

// What an unlinked pad is called outside its pipeline: a bin's ghost pad, a
// package's port. "conv_src".
std::string openName(const std::string& element, const std::string& padName);

// True when the name holds a template slot (%u, %d, %s).
bool isTemplateName(const std::string& padName);
// True when the pad's name is one the template gives: "sink_3" and "sink_%u".
// %u and %d stand for a number, %s for any text.
bool fitsTemplate(const std::string& padName, const std::string& templateName);
// "sink_%u", 3 -> "sink_3"; "" when the name has no %u or %d slot.
std::string expandSlot(const std::string& templateName, unsigned number);

}  // namespace gps::model

#endif  // GPS_V3_MODEL_PADKEY_PADKEY_H_
