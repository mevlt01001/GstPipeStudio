// spec.h – a custom element's definition: what plugin.json says, what kinds of
// element there are, and when it is right.
// Secret: plugin.json's keys, options and defaults; every rule a definition
// must follow, the kinds of element and what each asks of its ports. An unknown
// key and a value of the wrong type are errors, a missing "schema" is 1. The
// C++ made from it is forge.codegen's.
// SPDX-License-Identifier: MIT
#ifndef GPS_FORGE_SPEC_SPEC_H_
#define GPS_FORGE_SPEC_SPEC_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "json/json.h"

namespace gps::forge {

enum class Archetype {
  kAuto,
  kVideoFilter,
  kAudioFilter,
  kTransform,
  kSource,
  kSink,
  kGeneralElement
};
enum class Direction { kSink, kSrc };
enum class Presence { kAlways, kRequest, kSometimes };
enum class Caps {
  kVideoRaw,
  kVideoNvmm,
  kAudioRaw,
  kByteStream,
  kCustomMime,
  kAny
};
enum class Input { kDirect, kMailbox, kBoundedQueue };
enum class Overflow { kBlock, kDropOldest, kDropNewest };
enum class Coordination { kIndependent, kAllReady, kPtsWindow };
enum class PropertyType {
  kBool,
  kInt,
  kUInt,
  kInt64,
  kUInt64,
  kFloat,
  kDouble,
  kString
};
enum class Mutability { kNull, kReady, kPaused, kPlaying };

struct Port {
  std::string name;
  Direction direction = Direction::kSink;
  Presence presence = Presence::kAlways;
  Caps caps = Caps::kVideoRaw;
  std::string caps_detail;  // formats ("RGBA,NV12"), or more of the caps
                            // (",format=RGBA"); kCustomMime: all of them
  Input input = Input::kDirect;
  std::string mailbox_default;
  int queue_capacity = 8;
  Overflow overflow = Overflow::kBlock;
};

struct Property {
  std::string name, nick, blurb;
  PropertyType type = PropertyType::kInt;
  std::string default_value, min,
      max;  // "" = 0 (false, no text) and the type's own limits
  Mutability mutability = Mutability::kPlaying;
  bool controllable = false;
};

struct Spec {
  std::string id, long_name, description, klass, uri_protocol;
  std::string author = "GstPipeStudio", version = "0.1.0", license = "LGPL";
  Archetype archetype = Archetype::kAuto;
  std::vector<Port> ports;
  std::vector<Property> properties;
  std::vector<std::string> extra_pkg_config, extra_find_packages;
  Coordination coordination = Coordination::kIndependent;
  int tolerance_ms = 20;
  bool live = false, clock_sync = false;
};

// Reads and checks a definition; the string says why it is none.
std::variant<Spec, std::string> SpecOf(const std::string& text);
std::variant<Spec, std::string> SpecOf(const json::Value& object);
void Write(json::Writer& out,
           const Spec& spec);  // the members of plugin.json, inside an object
                               // the caller opened

std::optional<std::string> Problem(
    const Spec& spec);  // the first rule it breaks
std::optional<std::string> IdProblem(const std::string& id);

// An option's name in plugin.json, in the order of its enumeration; gps_elem's
// enumerators have the same names.
template <class E>
const std::vector<std::string>& Names();
template <class E>
const std::string& NameOf(E option) {
  return Names<E>()[static_cast<size_t>(option)];
}

// The kinds a new element can be, as a person types them ("video-filter").
std::vector<std::string> Kinds();
std::optional<Archetype> KindOf(std::string_view word);

// A new element's definition: its ports by archetype (a filter sink and src of
// its media in the formats a script can change, a source a src, a sink a sink,
// video; a transform and a general element sink and src of any caps). It
// follows every rule.
Spec Starter(const std::string& id, const std::string& long_name,
             Archetype archetype);

// What a definition means.
Archetype Resolved(const Spec& spec);  // Auto decided by the ports
bool Has(const Spec& spec, Direction direction);
std::string CapsText(const Port& port);
// The formats a raw video or audio port names ("RGBA,GRAY8"); none: any.
std::vector<std::string> FormatsOf(const Port& port);
std::string Category(
    const Spec& spec);  // its klass, or Source, Sink or Filter by its ports

// A property's default as a value of its type; nullopt when the text is none.
std::optional<bool> BoolOf(const std::string& text);
std::optional<double> FloatOf(
    const std::string& text);  // as near as a float comes
struct Range {
  std::variant<std::int64_t, std::uint64_t, double> value, min,
      max;  // all three hold the same type
};
std::optional<Range> RangeOf(
    const Property&
        property);  // of a number; nullopt also when it is out of its limits

// The names an element's id gives its files.
std::string SourceFile(const std::string& id);  // "<id>.cpp"
std::string ModuleName(
    const std::string& id);  // "gst<id>": what CMake calls it
std::string ModuleFile(const std::string& id);  // "libgst<id>.so"
constexpr const char* kCMakeFile = "CMakeLists.txt";

}  // namespace gps::forge

#endif  // GPS_FORGE_SPEC_SPEC_H_
