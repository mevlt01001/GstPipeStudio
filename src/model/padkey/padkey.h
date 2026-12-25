// padkey.h – the name of a pad inside a plan.
// Secret: the naming scheme. A src pad is known by its template and the order
// it came in ("src_%u#0"), because most Request pads ignore the number asked
// for and Sometimes pad names change from run to run; an Always pad is known by
// its name. A sink pad is its name or its Request template ("sink_%u"). No
// other module splits or joins '%', '#' or '.' in pad names.
// SPDX-License-Identifier: MIT
#ifndef GPS_MODEL_PADKEY_PADKEY_H_
#define GPS_MODEL_PADKEY_PADKEY_H_

#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <utility>

namespace gps::model {

// How a pad comes to exist; it decides how the pad is named (above).
enum class PadPresence { kAlways, kSometimes, kRequest };

struct SrcPadKey {
  std::string element;
  std::string
      template_name;  // the pad's own name when ordinal < 0 (an Always pad)
  int ordinal =
      -1;  // 0, 1, ... in arrival order among the pads of template_name

  bool operator==(const SrcPadKey& o) const {
    return std::tie(element, template_name, ordinal) ==
           std::tie(o.element, o.template_name, o.ordinal);
  }
  bool operator<(const SrcPadKey& o) const {
    return std::tie(element, template_name, ordinal) <
           std::tie(o.element, o.template_name, o.ordinal);
  }
};

struct SinkPadKey {
  std::string element;
  std::string name;  // an Always pad's name or a Request template; a template
                     // takes any number of links

  bool IsRequestTemplate() const;
  bool operator==(const SinkPadKey& o) const {
    return std::tie(element, name) == std::tie(o.element, o.name);
  }
  bool operator<(const SinkPadKey& o) const {
    return std::tie(element, name) < std::tie(o.element, o.name);
  }
};

// The pad part as written in a .conf file: "src" or "src_%u#0".
std::string PadText(const SrcPadKey& key);
// Reads PadText(); nullopt for an empty text.
std::optional<SrcPadKey> SrcFromText(const std::string& element,
                                     const std::string& text);
// The key of the pad that arrives as number `ordinal` of `template_name`; an
// Always pad keeps its name.
SrcPadKey SrcKeyOf(const std::string& element, const std::string& pad_name,
                   const std::string& template_name, bool always, int ordinal);
// The key of a sink pad: a Request pad is its template, any other its own name.
SinkPadKey SinkKeyOf(const std::string& element, const std::string& pad_name,
                     const std::string& template_name, PadPresence presence);

// "dm.audio_%u#0", "mix.sink_%u": how a pad is named in messages.
std::string DisplayName(const SrcPadKey& key);
// "member.pad" -> {"member", "pad"}: how a link or expose names a member inside
// a template reference.
std::optional<std::pair<std::string, std::string>> SplitMember(
    const std::string& text);
std::string DisplayName(const SinkPadKey& key);
// "dm.audio_0": how an output is called to someone who writes no pipeline text.
std::string SpokenName(const SrcPadKey& key);

// What an unlinked pad is called outside its pipeline: a bin's ghost pad, a
// package's port. "conv_src".
std::string OpenName(const std::string& element, const std::string& pad_name);

// True when the name holds a template slot (%u, %d, %s).
bool IsTemplateName(const std::string& pad_name);
// True when the pad's name is one the template gives: "sink_3" and "sink_%u".
// %u and %d stand for a number, %x for a hexadecimal one ("%08x" too), %s for
// any text.
bool FitsTemplate(const std::string& pad_name,
                  const std::string& template_name);
// "sink_%u", 3 -> "sink_3"; "" when the name has no %u or %d slot.
std::string ExpandSlot(const std::string& template_name, unsigned number);

// The names sink pads get, asked for one after the other: a Request template
// counts its pads from 0 ("sink_%u": "sink_0", "sink_1"), any other pad has its
// own name.
class SinkNames {
 public:
  std::string Next(const SinkPadKey& key);

 private:
  std::map<SinkPadKey, unsigned> given_;
};

}  // namespace gps::model

#endif  // GPS_MODEL_PADKEY_PADKEY_H_
