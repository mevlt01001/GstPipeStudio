// spec.h – a custom element's definition: what plugin.json says, what kinds of
// element there are, and when it is right. Secret (C28, C29): plugin.json's
// keys, options and defaults; every rule a definition must follow, the kinds of
// element and what each asks of its ports. v2's format and messages, with three
// rules stricter (docs/v3/step4-element-workshop.md §1.1): an unknown key and a
// value of the wrong type are errors, a missing "schema" is 1. The C++ made
// from it is forge.codegen's.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_FORGE_SPEC_SPEC_H_
#define GPS_V3_FORGE_SPEC_SPEC_H_

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "json/json.h"

namespace gps::forge {

enum class Archetype {
  Auto,
  VideoFilter,
  AudioFilter,
  Transform,
  Source,
  Sink,
  GeneralElement
};
enum class Direction { Sink, Src };
enum class Presence { Always, Request, Sometimes };
enum class Caps { VideoRaw, VideoNvmm, AudioRaw, ByteStream, CustomMime, Any };
enum class Input { Direct, Mailbox, BoundedQueue };
enum class Overflow { Block, DropOldest, DropNewest };
enum class Coordination { Independent, AllReady, PtsWindow };
enum class PropertyType {
  Bool,
  Int,
  UInt,
  Int64,
  UInt64,
  Float,
  Double,
  String
};
enum class Mutability { Null, Ready, Paused, Playing };

struct Port {
  std::string name;
  Direction direction = Direction::Sink;
  Presence presence = Presence::Always;
  Caps caps = Caps::VideoRaw;
  std::string capsDetail;  // formats ("RGBA,NV12"), or more of the caps
                           // (",format=RGBA"); CustomMime: all of them
  Input input = Input::Direct;
  std::string mailboxDefault;
  int queueCapacity = 8;
  Overflow overflow = Overflow::Block;
};

struct Property {
  std::string name, nick, blurb;
  PropertyType type = PropertyType::Int;
  std::string defaultValue, min,
      max;  // "" = 0 (false, no text) and the type's own limits
  Mutability mutability = Mutability::Playing;
  bool controllable = false;
};

struct Spec {
  std::string id, longName, description, klass, uriProtocol;
  std::string author = "GstPipeStudio", version = "0.1.0", license = "LGPL";
  Archetype archetype = Archetype::Auto;
  std::vector<Port> ports;
  std::vector<Property> properties;
  std::vector<std::string> extraPkgConfig, extraFindPackages;
  Coordination coordination = Coordination::Independent;
  int toleranceMs = 20;
  bool live = false, clockSync = false;
};

// Reads and checks a definition; the string says why it is none.
std::variant<Spec, std::string> specOf(const std::string& text);
std::variant<Spec, std::string> specOf(const json::Value& object);
void write(json::Writer& out,
           const Spec& spec);  // the members of plugin.json, inside an object
                               // the caller opened

std::optional<std::string> problem(
    const Spec& spec);  // the first rule it breaks
std::optional<std::string> idProblem(const std::string& id);

// An option's name in plugin.json, in the order of its enumeration; gps_elem's
// enumerators have the same names.
template <class E>
const std::vector<std::string>& names();
template <class E>
const std::string& nameOf(E option) {
  return names<E>()[static_cast<size_t>(option)];
}

// What a definition means.
Archetype resolved(const Spec& spec);  // Auto decided by the ports
bool has(const Spec& spec, Direction direction);
std::string capsText(const Port& port);
std::string category(
    const Spec& spec);  // its klass, or Source, Sink or Filter by its ports

// A property's default as a value of its type; nullopt when the text is none.
std::optional<bool> boolOf(const std::string& text);
std::optional<double> floatOf(
    const std::string& text);  // as near as a float comes
struct Range {
  std::variant<std::int64_t, std::uint64_t, double> value, min,
      max;  // all three hold the same type
};
std::optional<Range> rangeOf(
    const Property&
        property);  // of a number; nullopt also when it is out of its limits

// The names an element's id gives its files.
std::string sourceFile(const std::string& id);  // "<id>.cpp"
std::string moduleName(
    const std::string& id);  // "gst<id>": what CMake calls it
std::string moduleFile(const std::string& id);  // "libgst<id>.so"
constexpr const char* kCMakeFile = "CMakeLists.txt";

}  // namespace gps::forge

#endif  // GPS_V3_FORGE_SPEC_SPEC_H_
