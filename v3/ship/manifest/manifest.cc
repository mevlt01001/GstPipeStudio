// manifest.cc – see manifest.h.
// SPDX-License-Identifier: MIT
#include "ship/manifest/manifest.h"

#include "json/json.h"

namespace gps::ship {
namespace {

constexpr Param::Type kTypes[] = {Param::Type::String, Param::Type::Bool,
                                  Param::Type::Int64, Param::Type::Double};

// A text member of an object, "" when it has none.
std::string text(const json::Value& object, const char* key) {
  const json::Value* v = object.find(key);
  return v && v->type == json::Value::Type::String ? v->text : "";
}

const std::vector<json::Value>& items(const json::Value& object,
                                      const char* key) {
  static const std::vector<json::Value> none;
  const json::Value* v = object.find(key);
  return v ? v->items : none;
}

}  // namespace

const char* nameOf(Param::Type type) {
  switch (type) {
    case Param::Type::Bool:
      return "bool";
    case Param::Type::Int64:
      return "int64";
    case Param::Type::Double:
      return "double";
    case Param::Type::String:
      break;
  }
  return "string";
}

std::string toJson(const Manifest& m) {
  json::Writer w;
  w.beginObject()
      .key("name")
      .string(m.name)
      .key("version")
      .string(m.version)
      .key("description")
      .string(m.description);
  w.key("params").beginArray();
  for (const Param& p : m.params) {
    w.beginObject()
        .key("name")
        .string(p.name)
        .key("element")
        .string(p.element)
        .key("property")
        .string(p.property);
    w.key("type")
        .string(nameOf(p.type))
        .key("default")
        .string(p.defaultValue)
        .end();
  }
  w.end().key("ports").beginArray();
  for (const Port& p : m.ports) {
    w.beginObject()
        .key("name")
        .string(p.name)
        .key("element")
        .string(p.element)
        .key("pad")
        .string(p.pad);
    w.key("isSrc").boolean(p.isSrc).key("caps").string(p.caps).end();
  }
  return w.end().end().str();
}

std::optional<Manifest> manifestOf(const std::string& json) {
  const auto v = json::parse(json);
  if (!v || text(*v, "name").empty()) return std::nullopt;
  Manifest m{
      text(*v, "name"), text(*v, "version"), text(*v, "description"), {}, {}};
  for (const json::Value& p : items(*v, "params")) {
    Param param{text(p, "name"), text(p, "element"), text(p, "property"),
                text(p, "default")};
    for (Param::Type t : kTypes) {
      if (text(p, "type") == nameOf(t)) param.type = t;
    }
    m.params.push_back(std::move(param));
  }
  for (const json::Value& p : items(*v, "ports")) {
    const json::Value* isSrc = p.find("isSrc");
    m.ports.push_back({text(p, "name"), text(p, "element"), text(p, "pad"),
                       isSrc && isSrc->boolean, text(p, "caps")});
  }
  return m;
}

}  // namespace gps::ship
