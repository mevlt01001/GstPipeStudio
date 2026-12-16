// library.cc – the tools of the templates, pipelines kept to be used in others:
// list, look at, save. See table.h.
// SPDX-License-Identifier: MIT
#include <variant>

#include "ai/tools/table.h"
#include "ai/tools/tools.h"
#include "doc/editrules/editrules.h"
#include "doc/templates/templates.h"
#include "json/json.h"
#include "model/graph/graph.h"
#include "wire/wire.h"

namespace gps::ai {

Answer ListTemplates(const Studio& studio, const json::Value&, const Stop&) {
  json::Writer w;
  w.BeginObject().key("templates").BeginArray();
  const auto source = studio.session.templates();
  for (const doc::TemplateFile& f : studio.session.TemplateFiles()) {
    w.BeginObject().key("name").string(f.name).key("path").string(f.path);
    const auto content = source(f.name);
    if (auto* why = std::get_if<std::string>(&content)) {
      w.key("error").string(*why).end();
      continue;
    }
    const auto& graph = std::get<model::Graph>(content);
    w.key("elements").BeginArray();
    for (const auto& e : graph.elements()) w.string(e.factory);
    w.end().key("parameters").BeginArray();
    for (const auto& x : graph.exposed()) w.string(x.name);
    w.end().end();
  }
  return {w.end().end().str()};
}

Answer InspectTemplate(const Studio& studio, const json::Value& arguments,
                       const Stop&) {
  const std::string name = text(arguments, "template");
  const auto content = studio.session.templates()(name);
  if (auto* why = std::get_if<std::string>(&content)) {
    return {"template " + name + ": " + *why, false};
  }
  const auto& graph = std::get<model::Graph>(content);
  json::Writer w;
  w.BeginObject().key("name").string(name).key("pads").BeginArray();
  for (const auto& pad : doc::OpenPads(graph, studio.engine)) {
    w.BeginObject()
        .key("name")
        .string(pad.name)
        .key("direction")
        .string(pad.is_src ? "src" : "sink")
        .key("caps")
        .string(pad.caps)
        .end();
  }
  w.end().key("parameters").BeginArray();
  for (const auto& x : graph.exposed()) {
    w.BeginObject()
        .key("name")
        .string(x.name)
        .key("sets")
        .string(x.element + "." + x.property)
        .end();
  }
  return {w.end().key("graph").raw(wire::ToJson(graph)).end().str()};
}

Answer SaveTemplate(const Studio& studio, const json::Value& arguments,
                    const Stop&) {
  const std::string name = text(arguments, "name");
  if (auto why = studio.session.SaveTemplate(
          name, flag(arguments, "overwrite", false))) {
    return {*why, false};
  }
  json::Writer w;
  return {w.BeginObject()
              .key("ok")
              .boolean(true)
              .key("name")
              .string(name)
              .end()
              .str()};
}

}  // namespace gps::ai
