// docview.cc – see docview.h.
// SPDX-License-Identifier: MIT
#include "ui/docview/docview.h"

#include <optional>
#include <set>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "doc/editrules/editrules.h"
#include "doc/library/library.h"
#include "doc/session/session.h"
#include "doc/templates/templates.h"
#include "model/catalog/catalog.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"
#include "ui/canvas/canvas.h"
#include "ui/drawer/propertyform.h"

namespace gps::ui {
namespace {

const model::Graph::Template* Reference(const model::Graph& g,
                                        const std::string& id) {
  for (const model::Graph::Template& t : g.templates()) {
    if (t.id == id && g.IsReference(t)) return &t;
  }
  return nullptr;
}

const model::Graph::Link* LinkOf(const model::Graph& g,
                                 const model::SrcPadKey& key) {
  for (const model::Graph::Link& l : g.links()) {
    if (l.src == key) return &l;
  }
  return nullptr;
}

// A reference's template, as its file has it; none when it is not found.
std::optional<model::Graph> ContentOf(const doc::Session& session,
                                      const model::Graph::Template& t) {
  const std::string* name = t.Get("template");
  if (!name) return std::nullopt;
  auto content = session.templates()(*name);
  if (auto* g = std::get_if<model::Graph>(&content)) return std::move(*g);
  return std::nullopt;
}

std::optional<model::FactoryInfo> InfoOf(doc::Library& library,
                                         const std::string& factory) {
  auto answer = library.Factory(factory);
  if (auto* info = std::get_if<model::FactoryInfo>(&answer)) {
    return std::move(*info);
  }
  return std::nullopt;
}

void ShowReference(PropertyForm& form, const doc::Session& session,
                   const std::string& id, const model::Graph::Template& t) {
  std::vector<std::string> parameters;
  if (const auto content = ContentOf(session, t)) {
    for (const model::Graph::Expose& x : content->exposed()) {
      parameters.push_back(x.name);
    }
  }
  Values values;
  for (const auto& [key, value] : t.keys) {
    if (key.starts_with("prop.")) values[key.substr(5)] = value;
  }
  const std::string* name = t.Get("template");
  form.ShowTemplate(id, name ? *name : "", parameters, values);
}

void ShowLink(PropertyForm& form, const model::Graph& g, doc::Library& library,
              const model::Graph::Link& l) {
  std::vector<model::PropertyInfo> sink_pad;
  if (const model::Graph::Element* sink = g.Find(l.sink.element)) {
    if (const auto info = InfoOf(library, sink->factory)) {
      for (const model::PadTemplateInfo& p : info->pad_templates) {
        if (!p.is_src && p.name == l.sink.name) sink_pad = p.pad_properties;
      }
    }
  }
  form.ShowLink(model::DisplayName(l.src) + " → " + model::DisplayName(l.sink),
                l.caps, sink_pad, l.sink_pad_props);
}

}  // namespace

Pads PadsOf(const doc::Session& session, doc::Library& library) {
  const model::Graph& g = session.graph();
  Pads pads;
  for (const model::Graph::Element& e : g.elements()) {
    if (const auto info = InfoOf(library, e.factory)) {
      pads[e.name] = info->pad_templates;
    }
  }
  for (const model::Graph::Template& t : g.templates()) {
    if (!g.IsReference(t)) continue;
    if (const auto content = ContentOf(session, t)) {
      pads[t.id] = doc::OpenPads(*content, library);
    }
  }
  return pads;
}

void ShowSelected(PropertyForm& form, const doc::Session& session,
                  doc::Library& library, const Selection& selection) {
  const model::Graph& g = session.graph();
  if (const auto* id = std::get_if<std::string>(&selection)) {
    if (const model::Graph::Element* e = g.Find(*id)) {
      if (const auto info = InfoOf(library, e->factory)) {
        form.ShowElement(*id, *info, e->props);
        return;
      }
    }
    if (const model::Graph::Template* t = Reference(g, *id)) {
      ShowReference(form, session, *id, *t);
      return;
    }
  }
  if (const auto* key = std::get_if<model::SrcPadKey>(&selection)) {
    if (const model::Graph::Link* l = LinkOf(g, *key)) {
      ShowLink(form, g, library, *l);
      return;
    }
  }
  form.ShowNothing();
}

std::vector<std::string> FactoriesOf(const doc::Session& session,
                                     const model::Graph& graph) {
  std::set<std::string> all;
  for (const model::Graph::Element& e : graph.elements()) all.insert(e.factory);
  for (const model::Graph::Template& t : graph.templates()) {
    if (!graph.IsReference(t)) continue;
    if (const auto content = ContentOf(session, t)) {
      for (const std::string& f : FactoriesOf(session, *content)) {
        all.insert(f);
      }
    }
  }
  return {all.begin(), all.end()};
}

std::optional<std::string> TemplatePathOf(const doc::Session& session,
                                          const std::string& box) {
  const model::Graph::Template* t = Reference(session.graph(), box);
  const std::string* name = t ? t->Get("template") : nullptr;
  if (!name) return std::nullopt;
  for (const doc::TemplateFile& file : session.TemplateFiles()) {
    if (file.name == *name) return file.path;
  }
  return std::nullopt;
}

}  // namespace gps::ui
