// manifest.cc – see manifest.h.
// SPDX-License-Identifier: MIT
#include "ship/manifest/manifest.h"

#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "json/json.h"

namespace gps::ship {
namespace {

constexpr Param::Type kTypes[] = {Param::Type::kString, Param::Type::kBool,
                                  Param::Type::kInt64, Param::Type::kDouble};

// A text member of an object, "" when it has none.
std::string Text(const json::Value& object, const char* key) {
  const json::Value* v = object.Find(key);
  return v && v->type == json::Value::Type::kString ? v->text : "";
}

const std::vector<json::Value>& Items(const json::Value& object,
                                      const char* key) {
  static const std::vector<json::Value> kNone;
  const json::Value* v = object.Find(key);
  return v ? v->items : kNone;
}

}  // namespace

const char* NameOf(Param::Type type) {
  switch (type) {
    case Param::Type::kBool:
      return "bool";
    case Param::Type::kInt64:
      return "int64";
    case Param::Type::kDouble:
      return "double";
    case Param::Type::kString:
      break;
  }
  return "string";
}

std::string Dependencies(const std::set<std::string>& factories) {
  json::Writer w;
  w.BeginObject().Key("gstreamerElements").BeginArray();
  for (const auto& factory : factories) w.String(factory);
  return w.End().End().str();
}

std::string ToJson(const Manifest& m) {
  json::Writer w;
  w.BeginObject()
      .Key("name")
      .String(m.name)
      .Key("version")
      .String(m.version)
      .Key("description")
      .String(m.description);
  w.Key("params").BeginArray();
  for (const Param& p : m.params) {
    w.BeginObject()
        .Key("name")
        .String(p.name)
        .Key("element")
        .String(p.element)
        .Key("property")
        .String(p.property);
    w.Key("type")
        .String(NameOf(p.type))
        .Key("default")
        .String(p.default_value)
        .End();
  }
  w.End().Key("ports").BeginArray();
  for (const Port& p : m.ports) {
    w.BeginObject()
        .Key("name")
        .String(p.name)
        .Key("element")
        .String(p.element)
        .Key("pad")
        .String(p.pad);
    w.Key("isSrc").Boolean(p.is_src).Key("caps").String(p.caps).End();
  }
  return w.End().End().str();
}

std::optional<Manifest> ManifestOf(const std::string& json) {
  const auto v = json::Parse(json);
  if (!v || Text(*v, "name").empty()) return std::nullopt;
  Manifest m{
      Text(*v, "name"), Text(*v, "version"), Text(*v, "description"), {}, {}};
  for (const json::Value& p : Items(*v, "params")) {
    Param param{Text(p, "name"), Text(p, "element"), Text(p, "property"),
                Text(p, "default")};
    for (Param::Type t : kTypes) {
      if (Text(p, "type") == NameOf(t)) param.type = t;
    }
    m.params.push_back(std::move(param));
  }
  for (const json::Value& p : Items(*v, "ports")) {
    const json::Value* is_src = p.Find("isSrc");
    m.ports.push_back({Text(p, "name"), Text(p, "element"), Text(p, "pad"),
                       is_src && is_src->boolean, Text(p, "caps")});
  }
  return m;
}

}  // namespace gps::ship
