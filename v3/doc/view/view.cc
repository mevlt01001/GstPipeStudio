// view.cc – see view.h.
// SPDX-License-Identifier: MIT
#include "doc/view/view.h"

#include <optional>
#include <set>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "doc/diagram/diagram.h"
#include "doc/editrules/editrules.h"
#include "doc/library/library.h"
#include "doc/session/session.h"
#include "doc/templates/templates.h"
#include "engine/api/api.h"
#include "model/catalog/catalog.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"

namespace gps::doc {
namespace {

const model::Graph::Template* Reference(const model::Graph& g,
                                        const std::string& id) {
  for (const model::Graph::Template& t : g.templates()) {
    if (t.id == id && g.IsReference(t)) return &t;
  }
  return nullptr;
}

// A reference's template, as its file has it; none when it is not found.
std::optional<model::Graph> ContentOf(const Session& session,
                                      const model::Graph::Template& t) {
  const std::string* name = t.Get("template");
  if (!name) return std::nullopt;
  auto content = session.templates()(*name);
  if (auto* g = std::get_if<model::Graph>(&content)) return std::move(*g);
  return std::nullopt;
}

std::optional<model::FactoryInfo> InfoOf(Library& library,
                                         const std::string& factory) {
  auto answer = library.Factory(factory);
  if (auto* info = std::get_if<model::FactoryInfo>(&answer)) {
    return std::move(*info);
  }
  return std::nullopt;
}

}  // namespace

Pads PadsOf(const Session& session, Library& library) {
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
      pads[t.id] = OpenPads(*content, library);
    }
  }
  return pads;
}

Shown BoxShows(const Session& session, Library& library,
               const std::string& box) {
  const model::Graph& g = session.graph();
  if (const model::Graph::Element* e = g.Find(box)) {
    if (auto info = InfoOf(library, e->factory)) {
      return ElementView{box, std::move(*info), e->props};
    }
    return std::monostate{};
  }
  const model::Graph::Template* t = Reference(g, box);
  if (!t) return std::monostate{};
  ReferenceView view{box, "", {}, {}};
  if (const std::string* name = t->Get("template")) view.template_name = *name;
  if (const auto content = ContentOf(session, *t)) {
    for (const model::Graph::Expose& x : content->exposed()) {
      view.parameters.push_back(x.name);
    }
  }
  for (const auto& [key, value] : t->keys) {
    if (key.starts_with("prop.")) view.values[key.substr(5)] = value;
  }
  return view;
}

Shown LinkShows(const Session& session, Library& library,
                const model::SrcPadKey& link) {
  const model::Graph& g = session.graph();
  for (const model::Graph::Link& l : g.links()) {
    if (l.src != link) continue;
    LinkView view{
        model::DisplayName(l.src) + " → " + model::DisplayName(l.sink),
        l.caps,
        {},
        l.sink_pad_props};
    if (const model::Graph::Element* sink = g.Find(l.sink.element)) {
      if (const auto info = InfoOf(library, sink->factory)) {
        for (const model::PadTemplateInfo& p : info->pad_templates) {
          if (!p.is_src && p.name == l.sink.name) {
            view.sink_pad = p.pad_properties;
          }
        }
      }
    }
    return view;
  }
  return std::monostate{};
}

std::optional<std::string> OfferOf(const Session& session, Library& library,
                                   const std::string& box,
                                   const std::string& pad) {
  const auto key = model::SrcFromText(box, pad);
  if (!key) return std::nullopt;
  if (const auto& v = session.validation()) {
    for (const engine::PadReport& p : v->report.pads) {
      if (p.is_src && p.element == box && !p.allowed.empty() &&
          (p.identity == pad || p.template_name == key->template_name)) {
        return p.allowed;
      }
    }
  }
  const Pads pads = PadsOf(session, library);
  const auto it = pads.find(box);
  if (it == pads.end()) return std::nullopt;
  for (const model::PadTemplateInfo& p : it->second) {
    if (p.is_src && p.name == key->template_name) return p.caps;
  }
  return std::nullopt;
}

std::vector<std::string> FactoriesOf(const Session& session,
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

std::optional<std::string> TemplatePathOf(const Session& session,
                                          const std::string& box) {
  const model::Graph::Template* t = Reference(session.graph(), box);
  const std::string* name = t ? t->Get("template") : nullptr;
  if (!name) return std::nullopt;
  for (const TemplateFile& file : session.TemplateFiles()) {
    if (file.name == *name) return file.path;
  }
  return std::nullopt;
}

}  // namespace gps::doc
