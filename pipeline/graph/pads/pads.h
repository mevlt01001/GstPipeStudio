// pads.h – a pad and its address: what a pad is, how it is named in a graph (identity, key, the name a link holds),
// and how Request pads are numbered.
#pragma once

#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace gps {

// Pads are document-owned descriptors. Connections remain the single source of
// peer relationships; resolve peers by identity instead of keeping raw pointers.
struct Pad {
    enum class Direction { Source, Sink };
    enum class Presence { Always, Sometimes, Request };
    std::string identity, templateName;
    Direction direction = Direction::Source;
    Presence presence = Presence::Always;
    std::string templateCaps, negotiatedCaps, allowedCaps;
    std::string nativeName;    // what the last run called it ("video_0"), "" when it did not report the pad
    bool unknownData = false;  // the last run could not tell what flows out of it
};
// A pad's address in a graph, and the one encoder of the strings that name it: the canvas and the layout key pads by
// key(), and a link names its sink pad by linkName().
struct PadRef {
    std::string element;
    std::string identity;  // the pad's identity (Pad::identity): "src", "src_%u#0", a Request sink's "sink_%u#1"
    Pad::Direction direction = Pad::Direction::Source;

    bool isSrc() const { return direction == Pad::Direction::Source; }
    std::string templateName() const;  // "sink_%u#1" -> "sink_%u"; a plain pad name is its own template
    std::string linkName() const;      // what a Connection holds: a src pad's identity, a sink pad's templateName()
    std::string key() const;           // "<element>|<identity>|src" or "...|sink"
    static std::optional<PadRef> fromKey(const std::string& key);
    bool operator==(const PadRef& other) const;
    bool operator<(const PadRef& other) const;
};
// A link's address: its src pad, which has at most one link. id() names it to the layout and the canvas.
struct LinkRef {
    PadRef src;
    std::string id() const;  // "<src element>|<src pad>"
};

// "video_%u" and 0 -> "video_%u#0"
std::string padIdentity(const std::string& templateName, int index);
// "video_%u#0" -> true, "video_%u", 0. A plain pad name gives false.
bool splitPadIdentity(const std::string& identity, std::string* templateName, int* index);
// A sink pad name with a number slot is a Request template: any number of links may use it.
bool isTemplateName(const std::string& padName);
// "always" | "request" | anything else (sometimes), as GStreamer's presence is written in catalog and reports.
Pad::Presence presenceOf(const std::string& text);

// Elements whose src templates are all Request get one pad by default, others none (SPEC 4.2).
// srcTemplates: (template name, presence) of every src template.
std::map<std::string, int> defaultRequestSrc(const std::vector<std::pair<std::string, std::string>>& srcTemplates);

}  // namespace gps
