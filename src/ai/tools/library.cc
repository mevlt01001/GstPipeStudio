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
  w.BeginObject().Key("templates").BeginArray();
  const auto source = studio.session.templates();
  for (const doc::TemplateFile& f : studio.session.TemplateFiles()) {
    w.BeginObject().Key("name").String(f.name).Key("path").String(f.path);
    const auto content = source(f.name);
    if (auto* why = std::get_if<std::string>(&content)) {
      w.Key("error").String(*why).End();
      continue;
    }
    const auto& graph = std::get<model::Graph>(content);
    w.Key("elements").BeginArray();
    for (const auto& e : graph.elements()) w.String(e.factory);
    w.End().Key("parameters").BeginArray();
    for (const auto& x : graph.exposed()) w.String(x.name);
    w.End().End();
  }
  return {w.End().End().str()};
}

Answer InspectTemplate(const Studio& studio, const json::Value& arguments,
                       const Stop&) {
  const std::string name = Text(arguments, "template");
  const auto content = studio.session.templates()(name);
  if (auto* why = std::get_if<std::string>(&content)) {
    return {"template " + name + ": " + *why, false};
  }
  const auto& graph = std::get<model::Graph>(content);
  json::Writer w;
  w.BeginObject().Key("name").String(name).Key("pads").BeginArray();
  for (const auto& pad : doc::OpenPads(graph, studio.engine)) {
    w.BeginObject()
        .Key("name")
        .String(pad.name)
        .Key("direction")
        .String(pad.is_src ? "src" : "sink")
        .Key("caps")
        .String(pad.caps)
        .End();
  }
  w.End().Key("parameters").BeginArray();
  for (const auto& x : graph.exposed()) {
    w.BeginObject()
        .Key("name")
        .String(x.name)
        .Key("sets")
        .String(x.element + "." + x.property)
        .End();
  }
  return {w.End().Key("graph").Raw(wire::ToJson(graph)).End().str()};
}

Answer SaveTemplate(const Studio& studio, const json::Value& arguments,
                    const Stop&) {
  const std::string name = Text(arguments, "name");
  if (auto why = studio.session.SaveTemplate(
          name, Flag(arguments, "overwrite", false))) {
    return {*why, false};
  }
  if (studio.desk) studio.desk->Reread();
  json::Writer w;
  return {w.BeginObject()
              .Key("ok")
              .Boolean(true)
              .Key("name")
              .String(name)
              .End()
              .str()};
}

}  // namespace gps::ai
