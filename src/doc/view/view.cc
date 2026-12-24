// view.cc – see view.h.
// SPDX-License-Identifier: MIT
#include "doc/view/view.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <initializer_list>
#include <map>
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
#include "model/kind/kind.h"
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

// The name a box shows a property by: a reference's is its template's
// parameter, not the "<member>.<property>" it stands for.
std::string ShownName(const model::Graph* content,
                      const std::string& property) {
  if (content != nullptr) {
    for (const model::Graph::Expose& x : content->exposed()) {
      if (x.element + "." + x.property == property) return x.name;
    }
  }
  return property;
}

bool IsOneOf(std::string text, std::initializer_list<const char*> words) {
  std::ranges::transform(text, text.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return std::ranges::any_of(words, [&](const char* w) { return text == w; });
}

// Values as a form offers them: GStreamer takes a switch written as 1 or yes,
// and a choice by its number or its long name, too.
Values Spelled(Values values, const std::vector<model::PropertyInfo>& known) {
  for (const model::PropertyInfo& p : known) {
    const auto it = values.find(p.name);
    if (it == values.end()) continue;
    std::string& value = it->second;
    if (p.kind == "boolean") {
      if (IsOneOf(value, {"true", "t", "yes", "1"})) value = "true";
      if (IsOneOf(value, {"false", "f", "no", "0"})) value = "false";
    } else if (p.kind == "enum") {
      for (const model::EnumValue& e : p.enum_values) {
        if (value == e.value || value == e.name) {
          value = e.nick;
          break;
        }
      }
    }
  }
  return values;
}

Values OutsideOf(const model::Graph& g, const std::string& box,
                 const model::Graph* content) {
  Values outside;
  for (const model::Graph::Expose& x : g.exposed()) {
    if (x.element == box) outside[ShownName(content, x.property)] = x.name;
  }
  return outside;
}

// Each of the document's own links as it is, and as it was played: one of a
// reference is of an element its template placed.
std::vector<std::pair<model::SrcPadKey, model::SrcPadKey>> LinksPlayed(
    const Session& session) {
  const auto opened = Expand(session.graph(), session.templates());
  const auto* whole = std::get_if<model::Graph>(&opened);
  if (whole == nullptr) return {};
  std::vector<std::pair<model::SrcPadKey, model::SrcPadKey>> links;
  const auto& mine = session.graph().links();
  const std::size_t first = whole->links().size() - mine.size();
  for (std::size_t i = 0; i < mine.size(); ++i) {
    links.emplace_back(mine[i].src, whole->links()[first + i].src);
  }
  return links;
}

}  // namespace

Values ParametersOf(const Session& session) {
  const model::Graph& g = session.graph();
  Values parameters;
  for (const model::Graph::Expose& x : g.exposed()) {
    const model::Graph::Template* t = Reference(g, x.element);
    const auto content = t ? ContentOf(session, *t) : std::nullopt;
    parameters[x.name] =
        x.element + "." + ShownName(content ? &*content : nullptr, x.property);
  }
  return parameters;
}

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

std::map<std::string, model::Kind> KindsOf(const Session& session,
                                           Library& library, const Own& own) {
  std::map<std::string, model::Kind> kinds;
  for (const model::Graph::Element& e : session.graph().elements()) {
    if (const auto info = InfoOf(library, e.factory)) {
      kinds[e.name] = model::KindOf(info->entry, own);
    }
  }
  return kinds;
}

Shown BoxShows(const Session& session, Library& library, const std::string& box,
               const Own& own) {
  const model::Graph& g = session.graph();
  if (const model::Graph::Element* e = g.Find(box)) {
    if (auto info = InfoOf(library, e->factory)) {
      const model::Kind kind = model::KindOf(info->entry, own);
      Values values = Spelled(e->props, info->properties);
      return ElementView{box, kind, std::move(*info), std::move(values),
                         OutsideOf(g, box, nullptr)};
    }
    return UnknownView{box, e->factory, e->props};
  }
  const model::Graph::Template* t = Reference(g, box);
  if (!t) return std::monostate{};
  ReferenceView view{box, "", {}, {}, {}};
  if (const std::string* name = t->Get("template")) view.template_name = *name;
  if (const auto content = ContentOf(session, *t)) {
    for (const model::Graph::Expose& x : content->exposed()) {
      view.parameters.push_back(x.name);
    }
    view.outside = OutsideOf(g, box, &*content);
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
        l.sink_pad_props,
        {}};
    const auto flows = FlowsOf(session);
    if (const auto it = flows.find(link); it != flows.end()) {
      view.flowed = it->second;
    }
    if (const model::Graph::Element* sink = g.Find(l.sink.element)) {
      if (const auto info = InfoOf(library, sink->factory)) {
        for (const model::PadTemplateInfo& p : info->pad_templates) {
          if (!p.is_src && p.name == l.sink.name) {
            view.sink_pad = p.pad_properties;
            view.values = Spelled(l.sink_pad_props, view.sink_pad);
          }
        }
      }
    }
    return view;
  }
  return std::monostate{};
}

std::map<model::SrcPadKey, std::string> FlowsOf(const Session& session) {
  std::map<model::SrcPadKey, std::string> flows;
  const auto& validation = session.validation();
  if (!validation) return flows;
  std::map<std::pair<std::string, std::string>, std::string> seen;
  for (const engine::PadReport& p : validation->report.pads) {
    if (p.is_src && !p.caps.empty()) seen[{p.element, p.identity}] = p.caps;
  }
  for (const auto& [mine, there] : LinksPlayed(session)) {
    const auto it = seen.find({there.element, model::PadText(there)});
    if (it != seen.end()) flows[mine] = it->second;
  }
  return flows;
}

std::set<model::SrcPadKey> RefusedOf(const Session& session) {
  const auto& validation = session.validation();
  if (!validation) return {};
  const engine::Report& r = validation->report;
  std::set<model::SrcPadKey> refused;
  for (const auto& link : LinksPlayed(session)) {
    const model::SrcPadKey& there = link.second;
    const auto is_it = [&there](const engine::Diagnostic& d) {
      return d.is_error && d.element == there.element &&
             d.pad == model::PadText(there);
    };
    if (std::ranges::any_of(r.diagnostics, is_it) ||
        std::ranges::any_of(r.refused, [&there](const engine::LinkRefusal& l) {
          return l.src == there;
        })) {
      refused.insert(link.first);
    }
  }
  return refused;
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
