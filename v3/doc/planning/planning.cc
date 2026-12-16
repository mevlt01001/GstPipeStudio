// planning.cc – see planning.h.
// SPDX-License-Identifier: MIT
#include "doc/planning/planning.h"

#include <functional>
#include <set>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "doc/conffile/conffile.h"
#include "doc/templates/templates.h"
#include "model/graph/graph.h"
#include "model/plan/plan.h"
#include "os/files/files.h"

namespace gps::doc {

std::variant<model::Plan, model::PlanError> PlanOf(const model::Graph& graph) {
  // A template copy that holds nothing in the document is a reference;
  // doc.templates opens it before planning. A copy whose members are in the
  // document is only bookkeeping; its elements run as they are.
  for (const model::Graph::Template& t : graph.templates()) {
    if (graph.IsReference(t)) {
      return model::PlanError{"template " + *t.get("template") +
                              ": the reference was not opened"};
    }
  }

  model::Plan plan;
  for (const auto& e : graph.elements()) {
    plan.elements.push_back({e.name, e.factory, e.props, e.request_src});
  }
  for (const auto& l : graph.links()) {
    plan.links.push_back({l.src, l.sink, l.caps, l.sink_pad_props});
  }
  for (const auto& x : graph.exposed()) {
    plan.params.push_back({x.name, x.element, x.property});
  }
  if (auto error = model::check(plan)) return *error;
  return plan;
}

std::variant<model::Plan, std::string> PlanOfDocument(
    const model::Graph& graph, const std::string& folder,
    const std::vector<std::string>& libraries) {
  auto opened = expand(graph, FileSource(folder, libraries));
  if (auto* why = std::get_if<std::string>(&opened)) return *why;
  auto planned = PlanOf(std::get<model::Graph>(opened));
  if (auto* e = std::get_if<model::PlanError>(&planned)) return e->message;
  return std::get<model::Plan>(std::move(planned));
}

std::variant<model::Plan, std::string> PlanOfConf(
    std::string_view conf_text, const std::string& folder,
    const std::vector<std::string>& libraries) {
  auto read = ReadConf(conf_text);
  if (auto* e = std::get_if<ConfError>(&read)) return e->text();
  return PlanOfDocument(std::get<model::Graph>(read), folder, libraries);
}

std::variant<model::Plan, std::string> PlanOfFile(
    const std::string& path, const std::vector<std::string>& libraries) {
  const auto text = os::ReadFile(path);
  if (!text) return "cannot read " + path;
  return PlanOfConf(*text, os::FolderOf(path), libraries);
}

model::Plan reached(
    const model::Plan& plan,
    const std::function<bool(const std::string& factory)>& is_source) {
  std::set<std::string> in;
  std::vector<std::string> todo;
  for (const auto& e : plan.elements) {
    if (is_source(e.factory) && in.insert(e.name).second) {
      todo.push_back(e.name);
    }
  }
  while (!todo.empty()) {
    const std::string from = todo.back();
    todo.pop_back();
    for (const auto& l : plan.links) {
      if (l.src.element == from && in.insert(l.sink.element).second) {
        todo.push_back(l.sink.element);
      }
    }
  }
  model::Plan out;
  for (const auto& e : plan.elements) {
    if (in.count(e.name)) out.elements.push_back(e);
  }
  for (const auto& l : plan.links) {
    if (in.count(l.src.element)) out.links.push_back(l);  // its sink is in too
  }
  for (const auto& p : plan.params) {
    if (in.count(p.element)) out.params.push_back(p);
  }
  return out;
}

}  // namespace gps::doc
