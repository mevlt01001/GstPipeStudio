// library.cc – the tools of the templates, pipelines kept to be used in others:
// list, look at, save. See table.h.
// SPDX-License-Identifier: MIT
#include "ai/tools/table.h"
#include "doc/editrules/editrules.h"
#include "wire/wire.h"

namespace gps::ai {

Answer listTemplates(const Studio& studio, const json::Value&, const Stop&) {
  json::Writer w;
  w.beginObject().key("templates").beginArray();
  const auto source = studio.session.templates();
  for (const doc::TemplateFile& f : studio.session.templateFiles()) {
    w.beginObject().key("name").string(f.name).key("path").string(f.path);
    const auto content = source(f.name);
    if (auto* why = std::get_if<std::string>(&content)) {
      w.key("error").string(*why).end();
      continue;
    }
    const auto& graph = std::get<model::Graph>(content);
    w.key("elements").beginArray();
    for (const auto& e : graph.elements()) w.string(e.factory);
    w.end().key("parameters").beginArray();
    for (const auto& x : graph.exposed()) w.string(x.name);
    w.end().end();
  }
  return {w.end().end().str()};
}

Answer inspectTemplate(const Studio& studio, const json::Value& arguments,
                       const Stop&) {
  const std::string name = text(arguments, "template");
  const auto content = studio.session.templates()(name);
  if (auto* why = std::get_if<std::string>(&content))
    return {"template " + name + ": " + *why, false};
  const auto& graph = std::get<model::Graph>(content);
  json::Writer w;
  w.beginObject().key("name").string(name).key("pads").beginArray();
  for (const auto& pad : doc::openPads(graph, studio.engine))
    w.beginObject()
        .key("name")
        .string(pad.name)
        .key("direction")
        .string(pad.isSrc ? "src" : "sink")
        .key("caps")
        .string(pad.caps)
        .end();
  w.end().key("parameters").beginArray();
  for (const auto& x : graph.exposed())
    w.beginObject()
        .key("name")
        .string(x.name)
        .key("sets")
        .string(x.element + "." + x.property)
        .end();
  return {w.end().key("graph").raw(wire::toJson(graph)).end().str()};
}

Answer saveTemplate(const Studio& studio, const json::Value& arguments,
                    const Stop&) {
  const std::string name = text(arguments, "name");
  if (auto why = studio.session.saveTemplate(
          name, flag(arguments, "overwrite", false)))
    return {*why, false};
  json::Writer w;
  return {w.beginObject()
              .key("ok")
              .boolean(true)
              .key("name")
              .string(name)
              .end()
              .str()};
}

}  // namespace gps::ai
