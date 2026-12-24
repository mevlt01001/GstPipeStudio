// lookup.cc – see lookup.h.
// SPDX-License-Identifier: MIT
#include "doc/lookup/lookup.h"

#include <string>
#include <string_view>
#include <vector>

#include "model/graph/graph.h"
#include "search/search.h"

namespace gps::doc {
namespace {

// "location /home/me/door.mp4 loop true"
template <class Values>
std::string TextOf(const Values& values) {
  std::string text;
  for (const auto& [key, value] : values) text += key + " " + value + " ";
  return text;
}

}  // namespace

std::vector<std::string> LookUp(const model::Graph& graph,
                                std::string_view typed) {
  const search::Typed text(typed);
  std::vector<std::string> found;
  if (text.empty()) return found;
  const auto look = [&](const std::string& box, const std::string& what,
                        const std::string& values) {
    if (text.Rank({.name = box, .words = what, .about = values})) {
      found.push_back(box);
    }
  };
  for (const model::Graph::Element& e : graph.elements()) {
    look(e.name, e.factory, TextOf(e.props));
  }
  for (const model::Graph::Template& t : graph.templates()) {
    if (graph.IsReference(t)) look(t.id, "template", TextOf(t.keys));
  }
  return found;
}

}  // namespace gps::doc
