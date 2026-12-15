// spec.cc – see spec.h. fields() lists the keys of one object once; the Reader
// and the Writer walk that same list. The rules, their order and their messages
// are v2 studio/pluginspec's.
// SPDX-License-Identifier: MIT
#include "forge/spec/spec.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <regex>
#include <set>
#include <type_traits>

namespace gps::forge {

template <>
const std::vector<std::string>& names<Archetype>() {
  static const std::vector<std::string> n{
      "Auto",   "VideoFilter", "AudioFilter",   "Transform",
      "Source", "Sink",        "GeneralElement"};
  return n;
}
template <>
const std::vector<std::string>& names<Direction>() {
  static const std::vector<std::string> n{"Sink", "Src"};
  return n;
}
template <>
const std::vector<std::string>& names<Presence>() {
  static const std::vector<std::string> n{"Always", "Request", "Sometimes"};
  return n;
}
template <>
const std::vector<std::string>& names<Caps>() {
  static const std::vector<std::string> n{
      "VideoRaw", "VideoNvmm", "AudioRaw", "ByteStream", "CustomMime", "Any"};
  return n;
}
template <>
const std::vector<std::string>& names<Input>() {
  static const std::vector<std::string> n{"Direct", "Mailbox", "BoundedQueue"};
  return n;
}
template <>
const std::vector<std::string>& names<Overflow>() {
  static const std::vector<std::string> n{"Block", "DropOldest", "DropNewest"};
  return n;
}
template <>
const std::vector<std::string>& names<Coordination>() {
  static const std::vector<std::string> n{"Independent", "AllReady",
                                          "PtsWindow"};
  return n;
}
template <>
const std::vector<std::string>& names<PropertyType>() {
  static const std::vector<std::string> n{
      "Bool", "Int", "UInt", "Int64", "UInt64", "Float", "Double", "String"};
  return n;
}
template <>
const std::vector<std::string>& names<Mutability>() {
  static const std::vector<std::string> n{"Null", "Ready", "Paused", "Playing"};
  return n;
}

namespace {

// ---- plugin.json

template <class V>
void fields(V& v, Port& p) {
  v("name", p.name);
  v("direction", p.direction);
  v("presence", p.presence);
  v("capsPreset", p.caps);
  v("capsDetail", p.capsDetail);
  v("inputMode", p.input);
  v("mailboxDefault", p.mailboxDefault);
  v("queueCapacity", p.queueCapacity);
  v("overflowPolicy", p.overflow);
}
template <class V>
void fields(V& v, Property& p) {
  v("name", p.name);
  v("nick", p.nick);
  v("blurb", p.blurb);
  v("type", p.type);
  v("default", p.defaultValue);
  v("min", p.min);
  v("max", p.max);
  v("mutability", p.mutability);
  v("controllable", p.controllable);
}
template <class V>
void fields(V& v, Spec& s) {
  v("id", s.id);
  v("longName", s.longName);
  v("klass", s.klass);
  v("description", s.description);
  v("author", s.author);
  v("version", s.version);
  v("license", s.license);
  v("archetype", s.archetype);
  v("live", s.live);
  v("clockSync", s.clockSync);
  v("uriProtocol", s.uriProtocol);
  v("coordination", s.coordination);
  v("toleranceMs", s.toleranceMs);
  v("ports", s.ports);
  v("properties", s.properties);
  v("extraPkgConfig", s.extraPkgConfig);
  v("extraFindPackages", s.extraFindPackages);
}

class Writer {
 public:
  explicit Writer(json::Writer& out) : out_(out) {}
  template <class T>
  void operator()(const char* key, T& member) {
    out_.key(key);
    value(member);
  }

 private:
  void value(const std::string& s) { out_.string(s); }
  void value(bool b) { out_.boolean(b); }
  void value(int i) { out_.integer(i); }
  template <class T>
  void value(const std::vector<T>& all) {
    out_.beginArray();
    for (const T& one : all) value(one);
    out_.end();
  }
  template <class T>
  void value(const T& one) {
    if constexpr (std::is_enum_v<T>) {
      out_.string(nameOf(one));
    } else {
      out_.beginObject();
      fields(*this, const_cast<T&>(one));  // the Writer only reads
      out_.end();
    }
  }

  json::Writer& out_;
};

const char* unknownOption(const Spec&, Archetype) {
  return "Unknown plugin archetype.";
}
const char* unknownOption(const Spec&, Coordination) {
  return "Unknown queue coordination mode.";
}
template <class E>
const char* unknownOption(const Port&, E) {
  return "Unknown port option.";
}
template <class E>
const char* unknownOption(const Property&, E) {
  return "Unknown property option.";
}

// Fills one object's struct; the first thing wrong stays in why.
template <class T>
class Reader {
 public:
  using Type = json::Value::Type;

  Reader(const json::Value& object, T& into, std::string& why)
      : object_(object), into_(into), why_(why) {
    if (object.type != Type::Object)
      wrong("The element definition must be a JSON object.");
    fields(*this, into);
    for (const auto& [key, value] : object.members) {
      const bool schema = std::is_same_v<T, Spec> && key == "schema";
      if (!schema && !known_.count(key))
        wrong("unknown key in the element definition: " + key);
    }
  }
  template <class M>
  void operator()(const char* key, M& member) {
    known_.insert(key);
    key_ = key;
    if (const json::Value* v = object_.find(key)) get(*v, member);
  }

 private:
  void wrong(const std::string& why) {
    if (why_.empty()) why_ = why;
  }
  bool is(const json::Value& v, Type type, const char* what) {
    if (v.type != type)
      wrong(std::string("\"") + key_ + "\" in the element definition must be " +
            what + ".");
    return v.type == type;
  }
  void get(const json::Value& v, std::string& s) {
    if (is(v, Type::String, "a string")) s = v.text;
  }
  void get(const json::Value& v, bool& b) {
    if (is(v, Type::Bool, "true or false")) b = v.boolean;
  }
  void get(const json::Value& v, int& i) {
    if (!is(v, Type::Number, "a whole number")) return;
    if (v.number != std::floor(v.number) ||
        std::abs(v.number) > std::numeric_limits<int>::max())
      return wrong(std::string("\"") + key_ +
                   "\" in the element definition must be a whole number.");
    i = static_cast<int>(v.number);
  }
  template <class M>
  void get(const json::Value& v, std::vector<M>& all) {
    if (!is(v, Type::Array, "a list")) return;
    for (const json::Value& item : v.items) {
      all.emplace_back();
      get(item, all.back());
    }
  }
  template <class M>
  void get(const json::Value& v, M& one) {
    if constexpr (std::is_enum_v<M>) {
      const auto& options = names<M>();
      const auto found = std::find(options.begin(), options.end(), v.text);
      if (v.type != Type::String || found == options.end())
        return wrong(unknownOption(into_, one));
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

std::string trimmed(const std::string& text) {
  const char* const space = " \t\r\n\f\v";
  const size_t first = text.find_first_not_of(space);
  return first == std::string::npos
             ? ""
             : text.substr(first, text.find_last_not_of(space) - first + 1);
}
bool blank(const std::string& text) { return trimmed(text).empty(); }
bool matches(const char* pattern, const std::string& text) {
  return std::regex_match(text, std::regex(pattern));
}

// A number written as C would, whatever the locale; nullopt unless the whole
// text is one that fits.
template <class N>
std::optional<N> numberOf(const std::string& text) {
  std::string t = trimmed(text);
  if (t.size() > 1 && t[0] == '+' && t[1] != '-') t.erase(0, 1);
  N value{};
  const auto [end, error] =
      std::from_chars(t.data(), t.data() + t.size(), value);
  if (error != std::errc() || end != t.data() + t.size()) return std::nullopt;
  return value;
}

template <class N>
std::optional<N> limited(const std::string& text, N fallback) {
  if (blank(text)) return fallback;
  if constexpr (std::is_floating_point_v<N>) {
    const auto value = numberOf<double>(text);
    if (!value || !std::isfinite(*value) ||
        std::abs(*value) > std::numeric_limits<N>::max())
      return std::nullopt;
    return static_cast<N>(*value);
  } else {
    return numberOf<N>(text);
  }
}

template <class N>
std::optional<Range> range(const Property& p) {
  using Held = std::conditional_t<
      std::is_floating_point_v<N>, double,
      std::conditional_t<std::is_unsigned_v<N>, std::uint64_t, std::int64_t>>;
  const auto value = limited<N>(p.defaultValue, 0);
  const auto min = limited<N>(p.min, std::numeric_limits<N>::lowest()),
             max = limited<N>(p.max, std::numeric_limits<N>::max());
  if (!value || !min || !max || *min > *value || *value > *max)
    return std::nullopt;
  return Range{static_cast<Held>(*value), static_cast<Held>(*min),
               static_cast<Held>(*max)};
}

// ---- the rules

const char* standardName(const Port& p) {
  return p.direction == Direction::Sink ? "sink" : "src";
}

bool standard(const Port& p) {
  return p.name == standardName(p) && p.presence == Presence::Always &&
         p.input == Input::Direct;
}

bool valueFits(const Property& p) {
  switch (p.type) {
    case PropertyType::String:
      return true;
    case PropertyType::Bool:
      return boolOf(p.defaultValue).has_value();
    default:
      return rangeOf(p).has_value();
  }
}

std::optional<std::string> portProblem(const Port& p) {
  if (capsText(p).empty()) return "Enter caps for port " + p.name + ".";
  if (p.direction == Direction::Src) return std::nullopt;
  if (p.presence == Presence::Sometimes)
    return "Sometimes pads are supported on outputs.";
  if (p.presence == Presence::Request && p.input != Input::Direct)
    return "The generated Request input uses Direct mode.";
  if (p.input == Input::BoundedQueue && p.queueCapacity < 1)
    return "Queue capacity must be positive.";
  if (p.input == Input::Mailbox && capsText(p) == "application/x-float" &&
      !p.mailboxDefault.empty() && !floatOf(p.mailboxDefault))
    return "Enter a finite number for the mailbox default on " + p.name + ".";
  return std::nullopt;
}

std::optional<std::string> portsProblem(const Spec& spec) {
  if (spec.ports.empty()) return "Add at least one port.";
  std::set<std::string> taken;
  for (const Port& p : spec.ports) {
    const char* pattern = p.presence == Presence::Request
                              ? "[a-zA-Z][a-zA-Z0-9_]*(%[ud])?"
                              : "[a-zA-Z][a-zA-Z0-9_]*";
    if (!matches(pattern, p.name) || !taken.insert(p.name).second)
      return "Invalid or duplicate port name: " + p.name;
    if (auto why = portProblem(p)) return why;
  }
  return std::nullopt;
}

std::optional<std::string> archetypeProblem(const Spec& spec, Archetype kind) {
  if (kind == Archetype::GeneralElement) return std::nullopt;
  const auto sinks = std::count_if(
      spec.ports.begin(), spec.ports.end(),
      [](const Port& p) { return p.direction == Direction::Sink; });
  const auto sources = static_cast<long>(spec.ports.size()) - sinks;
  if (sinks != (kind == Archetype::Source ? 0 : 1) ||
      sources != (kind == Archetype::Sink ? 0 : 1))
    return "This archetype requires its standard number of input and output "
           "ports.";
  for (const Port& p : spec.ports) {
    if (!standard(p))
      return "Use the standard Direct sink and/or src ports, or select "
             "GeneralElement.";
    if (kind == Archetype::VideoFilter && p.caps != Caps::VideoRaw)
      return "VideoFilter requires system-memory raw video caps.";
    if (kind == Archetype::AudioFilter && p.caps != Caps::AudioRaw)
      return "AudioFilter requires raw audio caps.";
  }
  return std::nullopt;
}

std::optional<std::string> coordinationProblem(const Spec& spec,
                                               Archetype kind) {
  if (spec.coordination == Coordination::Independent) return std::nullopt;
  const auto queues =
      std::count_if(spec.ports.begin(), spec.ports.end(), [](const Port& p) {
        return p.direction == Direction::Sink &&
               p.presence == Presence::Always && p.input == Input::BoundedQueue;
      });
  if (kind != Archetype::GeneralElement || queues < 2)
    return "Queue coordination needs at least two Always inputs in "
           "BoundedQueue mode.";
  if (spec.toleranceMs < 0) return "The PTS tolerance must be zero or greater.";
  return std::nullopt;
}

std::optional<std::string> propertiesProblem(const Spec& spec) {
  std::set<std::string> taken{"name", "parent"};  // GObject's own
  for (const Property& p : spec.properties) {
    std::string canonical = p.name;  // GObject sees '_' as '-'
    std::replace(canonical.begin(), canonical.end(), '_', '-');
    if (!matches("[a-zA-Z][a-zA-Z0-9_-]*", p.name) ||
        !taken.insert(canonical).second)
      return "Invalid, reserved or duplicate property name: " + p.name;
    if (!valueFits(p))
      return "Check the default, minimum and maximum for property " + p.name +
             ".";
  }
  return std::nullopt;
}

// These names go into CMakeLists.txt as they are: a free text could be a
// command there.
std::optional<std::string> dependenciesProblem(const Spec& spec) {
  for (const auto* all : {&spec.extraPkgConfig, &spec.extraFindPackages})
    for (const std::string& name : *all)
      if (!matches("[a-zA-Z0-9_][a-zA-Z0-9_.+-]*", name))
        return "Invalid dependency name: " + name;
  return std::nullopt;
}

}  // namespace

std::variant<Spec, std::string> specOf(const std::string& text) {
  const auto value = json::parse(text);
  if (!value) return std::string("The element definition is not valid JSON.");
  return specOf(*value);
}

std::variant<Spec, std::string> specOf(const json::Value& object) {
  const json::Value* schema = object.find("schema");
  if (schema &&
      (schema->type != json::Value::Type::Number || schema->number != 1))
    return std::string("Unsupported plugin manifest schema.");
  Spec spec;
  std::string why;
  Reader<Spec>(object, spec, why);
  if (!why.empty()) return why;
  if (auto broken = problem(spec)) return *broken;
  return spec;
}

void write(json::Writer& out, const Spec& spec) {
  out.key("schema").integer(1);
  Writer writer(out);
  fields(writer, const_cast<Spec&>(spec));  // the Writer only reads
}

std::optional<std::string> idProblem(const std::string& id) {
  if (matches("[a-z][a-z0-9_]*", id)) return std::nullopt;
  return "Use a lowercase factory ID starting with a letter, followed by "
         "lowercase letters, digits or underscores.";
}

std::optional<std::string> problem(const Spec& spec) {
  if (auto why = idProblem(spec.id)) return why;
  if (blank(spec.longName)) return "Enter a display name.";
  if (blank(spec.author) || blank(spec.version) || blank(spec.license))
    return "Enter an author, version and license.";
  if (auto why = portsProblem(spec)) return why;
  const Archetype kind = resolved(spec);
  if (auto why = archetypeProblem(spec, kind)) return why;
  if (auto why = coordinationProblem(spec, kind)) return why;
  if (!spec.uriProtocol.empty() &&
      (kind != Archetype::Source ||
       !matches("[a-z][a-z0-9+.-]*", spec.uriProtocol)))
    return "Enter a valid URI scheme for a Source archetype.";
  if (auto why = propertiesProblem(spec)) return why;
  return dependenciesProblem(spec);
}

Archetype resolved(const Spec& spec) {
  if (spec.archetype != Archetype::Auto) return spec.archetype;
  if (!std::all_of(spec.ports.begin(), spec.ports.end(), standard))
    return Archetype::GeneralElement;
  if (spec.ports.size() == 1)
    return has(spec, Direction::Sink) ? Archetype::Sink : Archetype::Source;
  if (spec.ports.size() != 2 || !has(spec, Direction::Sink) ||
      !has(spec, Direction::Src))
    return Archetype::GeneralElement;
  auto both = [&](Caps caps) {
    return spec.ports[0].caps == caps && spec.ports[1].caps == caps;
  };
  if (both(Caps::VideoRaw)) return Archetype::VideoFilter;
  if (both(Caps::AudioRaw)) return Archetype::AudioFilter;
  return Archetype::Transform;
}

bool has(const Spec& spec, Direction direction) {
  return std::any_of(spec.ports.begin(), spec.ports.end(),
                     [&](const Port& p) { return p.direction == direction; });
}

std::string capsText(const Port& port) {
  static const char* const medias[]{"video/x-raw",
                                    "video/x-raw(memory:NVMM)",
                                    "audio/x-raw",
                                    "application/octet-stream",
                                    "",
                                    "ANY"};
  const std::string media = medias[static_cast<size_t>(port.caps)],
                    detail = trimmed(port.capsDetail);
  if (port.caps == Caps::CustomMime) return detail;
  if (port.caps == Caps::Any || detail.empty()) return media;
  if (detail[0] == ',') return media + detail;
  if (port.caps == Caps::ByteStream) return media;
  return media + ",format=(string){" + detail + "}";
}

std::string category(const Spec& spec) {
  if (!blank(spec.klass)) return spec.klass;
  if (!has(spec, Direction::Sink)) return "Source";
  if (!has(spec, Direction::Src)) return "Sink";
  return "Filter";
}

std::optional<bool> boolOf(const std::string& text) {
  std::string t = trimmed(text);
  for (char& c : t)
    c = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
  if (t == "true" || t == "1") return true;
  if (t.empty() || t == "false" || t == "0") return false;
  return std::nullopt;
}

std::optional<double> floatOf(const std::string& text) {
  const auto value = blank(text) ? std::nullopt : limited<float>(text, 0);
  return value ? std::optional<double>(*value) : std::nullopt;
}

std::optional<Range> rangeOf(const Property& p) {
  switch (p.type) {
    case PropertyType::Int:
      return range<std::int32_t>(p);
    case PropertyType::UInt:
      return range<std::uint32_t>(p);
    case PropertyType::Int64:
      return range<std::int64_t>(p);
    case PropertyType::UInt64:
      return range<std::uint64_t>(p);
    case PropertyType::Float:
      return range<float>(p);
    case PropertyType::Double:
      return range<double>(p);
    case PropertyType::Bool:
    case PropertyType::String:
      break;
  }
  return std::nullopt;
}

std::string sourceFile(const std::string& id) { return id + ".cpp"; }
std::string moduleName(const std::string& id) { return "gst" + id; }
std::string moduleFile(const std::string& id) {
  return "lib" + moduleName(id) + ".so";
}

}  // namespace gps::forge
