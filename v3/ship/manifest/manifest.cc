// manifest.cc – see manifest.h.
// SPDX-License-Identifier: MIT
#include "ship/manifest/manifest.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "json/json.h"

namespace gps::ship {
namespace {

constexpr Param::Type kTypes[] = {Param::Type::kString, Param::Type::kBool,
                                  Param::Type::kInt64, Param::Type::kDouble};

// A text member of an object, "" when it has none.
std::string text(const json::Value& object, const char* key) {
  const json::Value* v = object.find(key);
  return v && v->type == json::Value::Type::kString ? v->text : "";
}

const std::vector<json::Value>& items(const json::Value& object,
                                      const char* key) {
  static const std::vector<json::Value> kNone;
  const json::Value* v = object.find(key);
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

std::string ToJson(const Manifest& m) {
  json::Writer w;
  w.BeginObject()
      .key("name")
      .string(m.name)
      .key("version")
      .string(m.version)
      .key("description")
      .string(m.description);
  w.key("params").BeginArray();
  for (const Param& p : m.params) {
    w.BeginObject()
        .key("name")
        .string(p.name)
        .key("element")
        .string(p.element)
        .key("property")
        .string(p.property);
    w.key("type")
        .string(NameOf(p.type))
        .key("default")
        .string(p.default_value)
        .end();
  }
  w.end().key("ports").BeginArray();
  for (const Port& p : m.ports) {
    w.BeginObject()
        .key("name")
        .string(p.name)
        .key("element")
        .string(p.element)
        .key("pad")
        .string(p.pad);
    w.key("isSrc").boolean(p.is_src).key("caps").string(p.caps).end();
  }
  return w.end().end().str();
}

std::optional<Manifest> ManifestOf(const std::string& json) {
  const auto v = json::parse(json);
  if (!v || text(*v, "name").empty()) return std::nullopt;
  Manifest m{
      text(*v, "name"), text(*v, "version"), text(*v, "description"), {}, {}};
  for (const json::Value& p : items(*v, "params")) {
    Param param{text(p, "name"), text(p, "element"), text(p, "property"),
                text(p, "default")};
    for (Param::Type t : kTypes) {
      if (text(p, "type") == NameOf(t)) param.type = t;
    }
    m.params.push_back(std::move(param));
  }
  for (const json::Value& p : items(*v, "ports")) {
    const json::Value* is_src = p.find("isSrc");
    m.ports.push_back({text(p, "name"), text(p, "element"), text(p, "pad"),
                       is_src && is_src->boolean, text(p, "caps")});
  }
  return m;
}

}  // namespace gps::ship
