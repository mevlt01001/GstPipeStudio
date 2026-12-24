// spec.cc – see spec.h. Fields() lists the keys of one object once; the Reader
// and the Writer walk that same list.
// SPDX-License-Identifier: MIT
#include "forge/spec/spec.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <regex>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <variant>
#include <vector>

#include "json/json.h"

namespace gps::forge {

template <>
const std::vector<std::string>& Names<Archetype>() {
  static const std::vector<std::string> kN{
      "Auto",   "VideoFilter", "AudioFilter",   "Transform",
      "Source", "Sink",        "GeneralElement"};
  return kN;
}
template <>
const std::vector<std::string>& Names<Direction>() {
  static const std::vector<std::string> kN{"Sink", "Src"};
  return kN;
}
template <>
const std::vector<std::string>& Names<Presence>() {
  static const std::vector<std::string> kN{"Always", "Request", "Sometimes"};
  return kN;
}
template <>
const std::vector<std::string>& Names<Caps>() {
  static const std::vector<std::string> kN{
      "VideoRaw", "VideoNvmm", "AudioRaw", "ByteStream", "CustomMime", "Any"};
  return kN;
}
template <>
const std::vector<std::string>& Names<Input>() {
  static const std::vector<std::string> kN{"Direct", "Mailbox", "BoundedQueue"};
  return kN;
}
template <>
const std::vector<std::string>& Names<Overflow>() {
  static const std::vector<std::string> kN{"Block", "DropOldest", "DropNewest"};
  return kN;
}
template <>
const std::vector<std::string>& Names<Coordination>() {
  static const std::vector<std::string> kN{"Independent", "AllReady",
                                           "PtsWindow"};
  return kN;
}
template <>
const std::vector<std::string>& Names<PropertyType>() {
  static const std::vector<std::string> kN{
      "Bool", "Int", "UInt", "Int64", "UInt64", "Float", "Double", "String"};
  return kN;
}
template <>
const std::vector<std::string>& Names<Mutability>() {
  static const std::vector<std::string> kN{"Null", "Ready", "Paused",
                                           "Playing"};
  return kN;
}

namespace {

// ---- plugin.json

template <class V>
void Fields(V& v, Port& p) {
  v("name", p.name);
  v("direction", p.direction);
  v("presence", p.presence);
  v("capsPreset", p.caps);
  v("capsDetail", p.caps_detail);
  v("inputMode", p.input);
  v("mailboxDefault", p.mailbox_default);
  v("queueCapacity", p.queue_capacity);
  v("overflowPolicy", p.overflow);
}
template <class V>
void Fields(V& v, Property& p) {
  v("name", p.name);
  v("nick", p.nick);
  v("blurb", p.blurb);
  v("type", p.type);
  v("default", p.default_value);
  v("min", p.min);
  v("max", p.max);
  v("mutability", p.mutability);
  v("controllable", p.controllable);
}
template <class V>
void Fields(V& v, Spec& s) {
  v("id", s.id);
  v("longName", s.long_name);
  v("klass", s.klass);
  v("description", s.description);
  v("author", s.author);
  v("version", s.version);
  v("license", s.license);
  v("archetype", s.archetype);
  v("live", s.live);
  v("clockSync", s.clock_sync);
  v("uriProtocol", s.uri_protocol);
  v("coordination", s.coordination);
  v("toleranceMs", s.tolerance_ms);
  v("ports", s.ports);
  v("properties", s.properties);
  v("extraPkgConfig", s.extra_pkg_config);
  v("extraFindPackages", s.extra_find_packages);
}

class Writer {
 public:
  explicit Writer(json::Writer& out) : out_(out) {}
  template <class T>
  void operator()(const char* key, T& member) {
    out_.Key(key);
    value(member);
  }

 private:
  void value(const std::string& s) { out_.String(s); }
  void value(bool b) { out_.Boolean(b); }
  void value(int i) { out_.Integer(i); }
  template <class T>
  void value(const std::vector<T>& all) {
    out_.BeginArray();
    for (const T& one : all) value(one);
    out_.End();
  }
  template <class T>
  void value(const T& one) {
    if constexpr (std::is_enum_v<T>) {
      out_.String(NameOf(one));
    } else {
      out_.BeginObject();
      Fields(*this, const_cast<T&>(one));  // the Writer only reads
      out_.End();
    }
  }

  json::Writer& out_;
};

const char* UnknownOption(const Spec&, Archetype) {
  return "Unknown plugin archetype.";
}
const char* UnknownOption(const Spec&, Coordination) {
  return "Unknown queue coordination mode.";
}
template <class E>
const char* UnknownOption(const Port&, E) {
  return "Unknown port option.";
}
template <class E>
const char* UnknownOption(const Property&, E) {
  return "Unknown property option.";
}

// Fills one object's struct; the first thing wrong stays in why.
template <class T>
class Reader {
 public:
  using Type = json::Value::Type;

  Reader(const json::Value& object, T& into, std::string& why)
      : object_(object), into_(into), why_(why) {
    if (object.type != Type::kObject) {
      Wrong("The element definition must be a JSON object.");
    }
    Fields(*this, into);
    for (const auto& [key, value] : object.members) {
      const bool schema = std::is_same_v<T, Spec> && key == "schema";
      if (!schema && !known_.count(key)) {
        Wrong("unknown key in the element definition: " + key);
      }
    }
  }
  template <class M>
  void operator()(const char* key, M& member) {
    known_.insert(key);
    key_ = key;
    if (const json::Value* v = object_.Find(key)) Get(*v, member);
  }

 private:
  void Wrong(const std::string& why) {
    if (why_.empty()) why_ = why;
  }
  bool Is(const json::Value& v, Type type, const char* what) {
    if (v.type != type) {
      Wrong(std::string("\"") + key_ + "\" in the element definition must be " +
            what + ".");
    }
    return v.type == type;
  }
  void Get(const json::Value& v, std::string& s) {
    if (Is(v, Type::kString, "a string")) s = v.text;
  }
  void Get(const json::Value& v, bool& b) {
    if (Is(v, Type::kBool, "true or false")) b = v.boolean;
  }
  void Get(const json::Value& v, int& i) {
    if (!Is(v, Type::kNumber, "a whole number")) return;
    if (v.number != std::floor(v.number) ||
        std::abs(v.number) > std::numeric_limits<int>::max()) {
      return Wrong(std::string("\"") + key_ +
                   "\" in the element definition must be a whole number.");
    }
    i = static_cast<int>(v.number);
  }
  template <class M>
  void Get(const json::Value& v, std::vector<M>& all) {
    if (!Is(v, Type::kArray, "a list")) return;
    for (const json::Value& item : v.items) {
      all.emplace_back();
      Get(item, all.back());
    }
  }
  template <class M>
  void Get(const json::Value& v, M& one) {
    if constexpr (std::is_enum_v<M>) {
      const auto& options = Names<M>();
      const auto found = std::find(options.begin(), options.end(), v.text);
      if (v.type != Type::kString || found == options.end()) {
        return Wrong(UnknownOption(into_, one));
      }
      one = static_cast<M>(found - options.begin());
    } else {
      Reader<M>(v, one, why_);
    }
  }

  const json::Value& object_;
  T& into_;
  std::string& why_;
  const char* key_ = "";
  std::set<std::string> known_;
};

// ---- texts

std::string Trimmed(const std::string& text) {
  const char* const space = " \t\r\n\f\v";
  const size_t first = text.find_first_not_of(space);
  return first == std::string::npos
             ? ""
             : text.substr(first, text.find_last_not_of(space) - first + 1);
}
bool Blank(const std::string& text) { return Trimmed(text).empty(); }
bool Matches(const char* pattern, const std::string& text) {
  return std::regex_match(text, std::regex(pattern));
}

// A number written as C would, whatever the locale; nullopt unless the whole
// text is one that fits.
template <class N>
std::optional<N> NumberOf(const std::string& text) {
  std::string t = Trimmed(text);
  if (t.size() > 1 && t[0] == '+' && t[1] != '-') t.erase(0, 1);
  N value{};
  const auto [end, error] =
      std::from_chars(t.data(), t.data() + t.size(), value);
  if (error != std::errc() || end != t.data() + t.size()) return std::nullopt;
  return value;
}

template <class N>
std::optional<N> Limited(const std::string& text, N fallback) {
  if (Blank(text)) return fallback;
  if constexpr (std::is_floating_point_v<N>) {
    const auto value = NumberOf<double>(text);
    if (!value || !std::isfinite(*value) ||
        std::abs(*value) > std::numeric_limits<N>::max()) {
      return std::nullopt;
    }
    return static_cast<N>(*value);
  } else {
    return NumberOf<N>(text);
  }
}

template <class N>
std::optional<Range> range(const Property& p) {
  using Held = std::conditional_t<
      std::is_floating_point_v<N>, double,
      std::conditional_t<std::is_unsigned_v<N>, std::uint64_t, std::int64_t>>;
  const auto value = Limited<N>(p.default_value, 0);
  const auto min = Limited<N>(p.min, std::numeric_limits<N>::lowest()),
             max = Limited<N>(p.max, std::numeric_limits<N>::max());
  if (!value || !min || !max || *min > *value || *value > *max) {
    return std::nullopt;
  }
  return Range{static_cast<Held>(*value), static_cast<Held>(*min),
               static_cast<Held>(*max)};
}

// ---- the rules

const char* StandardName(const Port& p) {
  return p.direction == Direction::kSink ? "sink" : "src";
}

bool Standard(const Port& p) {
  return p.name == StandardName(p) && p.presence == Presence::kAlways &&
         p.input == Input::kDirect;
}

bool ValueFits(const Property& p) {
  switch (p.type) {
    case PropertyType::kString:
      return true;
    case PropertyType::kBool:
      return BoolOf(p.default_value).has_value();
    default:
      return RangeOf(p).has_value();
  }
}

std::optional<std::string> PortProblem(const Port& p) {
  if (CapsText(p).empty()) return "Enter caps for port " + p.name + ".";
  if (p.direction == Direction::kSrc) return std::nullopt;
  if (p.presence == Presence::kSometimes) {
    return "Sometimes pads are supported on outputs.";
  }
  if (p.presence == Presence::kRequest && p.input != Input::kDirect) {
    return "The generated Request input uses Direct mode.";
  }
  if (p.input == Input::kBoundedQueue && p.queue_capacity < 1) {
    return "Queue capacity must be positive.";
  }
  if (p.input == Input::kMailbox && CapsText(p) == "application/x-float" &&
      !p.mailbox_default.empty() && !FloatOf(p.mailbox_default)) {
    return "Enter a finite number for the mailbox default on " + p.name + ".";
  }
  return std::nullopt;
}

std::optional<std::string> PortsProblem(const Spec& spec) {
  if (spec.ports.empty()) return "Add at least one port.";
  std::set<std::string> taken;
  for (const Port& p : spec.ports) {
    const char* pattern = p.presence == Presence::kRequest
                              ? "[a-zA-Z][a-zA-Z0-9_]*(%[ud])?"
                              : "[a-zA-Z][a-zA-Z0-9_]*";
    if (!Matches(pattern, p.name) || !taken.insert(p.name).second) {
      return "Invalid or duplicate port name: " + p.name;
    }
    if (auto why = PortProblem(p)) return why;
  }
  return std::nullopt;
}

std::optional<std::string> ArchetypeProblem(const Spec& spec, Archetype kind) {
  if (kind == Archetype::kGeneralElement) return std::nullopt;
  const auto sinks = std::count_if(
      spec.ports.begin(), spec.ports.end(),
      [](const Port& p) { return p.direction == Direction::kSink; });
  const auto sources = static_cast<std::int64_t>(spec.ports.size()) - sinks;
  if (sinks != (kind == Archetype::kSource ? 0 : 1) ||
      sources != (kind == Archetype::kSink ? 0 : 1)) {
    return "This archetype requires its standard number of input and output "
           "ports.";
  }
  for (const Port& p : spec.ports) {
    if (!Standard(p)) {
      return "Use the standard Direct sink and/or src ports, or select "
             "GeneralElement.";
    }
    if (kind == Archetype::kVideoFilter && p.caps != Caps::kVideoRaw) {
      return "VideoFilter requires system-memory raw video caps.";
    }
    if (kind == Archetype::kAudioFilter && p.caps != Caps::kAudioRaw) {
      return "AudioFilter requires raw audio caps.";
    }
  }
  return std::nullopt;
}

std::optional<std::string> CoordinationProblem(const Spec& spec,
                                               Archetype kind) {
  if (spec.coordination == Coordination::kIndependent) return std::nullopt;
  const auto queues =
      std::count_if(spec.ports.begin(), spec.ports.end(), [](const Port& p) {
        return p.direction == Direction::kSink &&
               p.presence == Presence::kAlways &&
               p.input == Input::kBoundedQueue;
      });
  if (kind != Archetype::kGeneralElement || queues < 2) {
    return "Queue coordination needs at least two Always inputs in "
           "BoundedQueue mode.";
  }
  if (spec.tolerance_ms < 0) {
    return "The PTS tolerance must be zero or greater.";
  }
  return std::nullopt;
}

std::optional<std::string> PropertiesProblem(const Spec& spec) {
  std::set<std::string> taken{"name", "parent"};  // GObject's own
  for (const Property& p : spec.properties) {
    std::string canonical = p.name;  // GObject sees '_' as '-'
    std::replace(canonical.begin(), canonical.end(), '_', '-');
    if (!Matches("[a-zA-Z][a-zA-Z0-9_-]*", p.name) ||
        !taken.insert(canonical).second) {
      return "Invalid, reserved or duplicate property name: " + p.name;
    }
    if (!ValueFits(p)) {
      return "Check the default, minimum and maximum for property " + p.name +
             ".";
    }
  }
  return std::nullopt;
}

// These names go into CMakeLists.txt as they are: a free text could be a
// command there.
std::optional<std::string> DependenciesProblem(const Spec& spec) {
  for (const auto* all : {&spec.extra_pkg_config, &spec.extra_find_packages}) {
    for (const std::string& name : *all) {
      if (!Matches("[a-zA-Z0-9_][a-zA-Z0-9_.+-]*", name)) {
        return "Invalid dependency name: " + name;
      }
    }
  }
  return std::nullopt;
}

}  // namespace

std::variant<Spec, std::string> SpecOf(const std::string& text) {
  const auto value = json::Parse(text);
  if (!value) return std::string("The element definition is not valid JSON.");
  return SpecOf(*value);
}

std::variant<Spec, std::string> SpecOf(const json::Value& object) {
  const json::Value* schema = object.Find("schema");
  if (schema &&
      (schema->type != json::Value::Type::kNumber || schema->number != 1)) {
    return std::string("Unsupported plugin manifest schema.");
  }
  Spec spec;
  std::string why;
  Reader<Spec>(object, spec, why);
  if (!why.empty()) return why;
  if (auto broken = Problem(spec)) return *broken;
  return spec;
}

void Write(json::Writer& out, const Spec& spec) {
  out.Key("schema").Integer(1);
  Writer writer(out);
  Fields(writer, const_cast<Spec&>(spec));  // the Writer only reads
}

std::optional<std::string> IdProblem(const std::string& id) {
  if (Matches("[a-z][a-z0-9_]*", id)) return std::nullopt;
  return "Use a lowercase factory ID starting with a letter, followed by "
         "lowercase letters, digits or underscores.";
}

std::optional<std::string> Problem(const Spec& spec) {
  if (auto why = IdProblem(spec.id)) return why;
  if (Blank(spec.long_name)) return "Enter a display name.";
  if (Blank(spec.author) || Blank(spec.version) || Blank(spec.license)) {
    return "Enter an author, version and license.";
  }
  if (auto why = PortsProblem(spec)) return why;
  const Archetype kind = Resolved(spec);
  if (auto why = ArchetypeProblem(spec, kind)) return why;
  if (auto why = CoordinationProblem(spec, kind)) return why;
  if (!spec.uri_protocol.empty() &&
      (kind != Archetype::kSource ||
       !Matches("[a-z][a-z0-9+.-]*", spec.uri_protocol))) {
    return "Enter a valid URI scheme for a Source archetype.";
  }
  if (auto why = PropertiesProblem(spec)) return why;
  return DependenciesProblem(spec);
}

std::vector<std::string> Kinds() {
  std::vector<std::string> kinds;
  for (const std::string& name : Names<Archetype>()) {
    if (name == NameOf(Archetype::kAuto)) continue;  // no kind of its own
    std::string& word = kinds.emplace_back();
    for (const char c : name) {
      const bool capital = c >= 'A' && c <= 'Z';
      if (capital && !word.empty()) word += '-';
      word += static_cast<char>(capital ? c - 'A' + 'a' : c);
    }
  }
  return kinds;
}

std::optional<Archetype> KindOf(std::string_view word) {
  const std::vector<std::string> kinds = Kinds();
  const auto at = std::find(kinds.begin(), kinds.end(), word);
  if (at == kinds.end()) return std::nullopt;
  return static_cast<Archetype>(at - kinds.begin() + 1);  // after kAuto
}

Spec Starter(const std::string& id, const std::string& long_name,
             Archetype archetype) {
  Spec spec;
  spec.id = id;
  spec.long_name = long_name;
  spec.archetype = archetype;
  const auto port = [](const char* name, Direction direction, Caps caps,
                       const char* formats = "") {
    Port p;
    p.name = name;
    p.direction = direction;
    p.caps = caps;
    p.caps_detail = formats;
    return p;
  };
  // Those a script can change (forge.script's test holds them to it). With any
  // format the neighbours would agree on one it cannot, and nothing happens.
  const char* const pixels = "RGBA,BGRA,RGBx,BGRx,RGB,BGR";
  const char* const samples = "S16LE,F32LE";
  switch (archetype) {
    case Archetype::kSource:
      spec.ports = {port("src", Direction::kSrc, Caps::kVideoRaw)};
      break;
    case Archetype::kSink:
      spec.ports = {port("sink", Direction::kSink, Caps::kVideoRaw)};
      break;
    case Archetype::kAudioFilter:
      spec.ports = {port("sink", Direction::kSink, Caps::kAudioRaw, samples),
                    port("src", Direction::kSrc, Caps::kAudioRaw, samples)};
      break;
    case Archetype::kTransform:
    case Archetype::kGeneralElement:
      spec.ports = {port("sink", Direction::kSink, Caps::kAny),
                    port("src", Direction::kSrc, Caps::kAny)};
      break;
    case Archetype::kAuto:
    case Archetype::kVideoFilter:
      spec.ports = {port("sink", Direction::kSink, Caps::kVideoRaw, pixels),
                    port("src", Direction::kSrc, Caps::kVideoRaw, pixels)};
      break;
  }
  return spec;
}

Archetype Resolved(const Spec& spec) {
  if (spec.archetype != Archetype::kAuto) return spec.archetype;
  if (!std::all_of(spec.ports.begin(), spec.ports.end(), Standard)) {
    return Archetype::kGeneralElement;
  }
  if (spec.ports.size() == 1) {
    return Has(spec, Direction::kSink) ? Archetype::kSink : Archetype::kSource;
  }
  if (spec.ports.size() != 2 || !Has(spec, Direction::kSink) ||
      !Has(spec, Direction::kSrc)) {
    return Archetype::kGeneralElement;
  }
  auto both = [&](Caps caps) {
    return spec.ports[0].caps == caps && spec.ports[1].caps == caps;
  };
  if (both(Caps::kVideoRaw)) return Archetype::kVideoFilter;
  if (both(Caps::kAudioRaw)) return Archetype::kAudioFilter;
  return Archetype::kTransform;
}

bool Has(const Spec& spec, Direction direction) {
  return std::any_of(spec.ports.begin(), spec.ports.end(),
                     [&](const Port& p) { return p.direction == direction; });
}

std::string CapsText(const Port& port) {
  static const char* const kMedias[]{"video/x-raw",
                                     "video/x-raw(memory:NVMM)",
                                     "audio/x-raw",
                                     "application/octet-stream",
                                     "",
                                     "ANY"};
  const std::string media = kMedias[static_cast<size_t>(port.caps)],
                    detail = Trimmed(port.caps_detail);
  if (port.caps == Caps::kCustomMime) return detail;
  if (port.caps == Caps::kAny || detail.empty()) return media;
  if (detail[0] == ',') return media + detail;
  if (port.caps == Caps::kByteStream) return media;
  return media + ",format=(string){" + detail + "}";
}

std::vector<std::string> FormatsOf(const Port& port) {
  const std::string detail = Trimmed(port.caps_detail);
  std::vector<std::string> formats;
  if ((port.caps != Caps::kVideoRaw && port.caps != Caps::kAudioRaw) ||
      detail.empty() || detail[0] == ',') {
    return formats;
  }
  size_t from = 0;
  while (from <= detail.size()) {
    const size_t comma = std::min(detail.find(',', from), detail.size());
    const std::string one = Trimmed(detail.substr(from, comma - from));
    if (!one.empty()) formats.push_back(one);
    from = comma + 1;
  }
  return formats;
}

std::string Category(const Spec& spec) {
  if (!Blank(spec.klass)) return spec.klass;
  if (!Has(spec, Direction::kSink)) return "Source";
  if (!Has(spec, Direction::kSrc)) return "Sink";
  return "Filter";
}

std::optional<bool> BoolOf(const std::string& text) {
  std::string t = Trimmed(text);
  for (char& c : t) {
    c = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
  }
  if (t == "true" || t == "1") return true;
  if (t.empty() || t == "false" || t == "0") return false;
  return std::nullopt;
}

std::optional<double> FloatOf(const std::string& text) {
  const auto value = Blank(text) ? std::nullopt : Limited<float>(text, 0);
  return value ? std::optional<double>(*value) : std::nullopt;
}

std::optional<Range> RangeOf(const Property& p) {
  switch (p.type) {
    case PropertyType::kInt:
      return range<std::int32_t>(p);
    case PropertyType::kUInt:
      return range<std::uint32_t>(p);
    case PropertyType::kInt64:
      return range<std::int64_t>(p);
    case PropertyType::kUInt64:
      return range<std::uint64_t>(p);
    case PropertyType::kFloat:
      return range<float>(p);
    case PropertyType::kDouble:
      return range<double>(p);
    case PropertyType::kBool:
    case PropertyType::kString:
      break;
  }
  return std::nullopt;
}

std::string SourceFile(const std::string& id) { return id + ".cpp"; }
std::string ModuleName(const std::string& id) { return "gst" + id; }
std::string ModuleFile(const std::string& id) {
  return "lib" + ModuleName(id) + ".so";
}

}  // namespace gps::forge
