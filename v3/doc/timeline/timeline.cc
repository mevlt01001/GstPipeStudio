// timeline.cc – see timeline.h.
// SPDX-License-Identifier: MIT
#include "doc/timeline/timeline.h"

#include <cstddef>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "doc/conffile/conffile.h"
#include "doc/versions/versions.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"
#include "os/files/files.h"

namespace gps::doc {
namespace {

using model::Graph;

constexpr std::size_t kNamed = 3;  // boxes told by name; the rest is counted

// What a box is set to, by its name; two alike have the same text.
std::map<std::string, std::string> BoxesOf(const Graph& g) {
  std::map<std::string, std::string> out;
  for (const Graph::Element& e : g.elements()) {
    std::string& text = out[e.name] = e.factory + "\n";
    for (const auto& [key, value] : e.props) text += key + "=" + value + "\n";
  }
  for (const Graph::Template& t : g.templates()) {
    if (!g.IsReference(t)) continue;  // its elements are there
    std::string& text = out[t.id];
    for (const auto& [key, value] : t.keys) text += key + "=" + value + "\n";
  }
  return out;
}

std::set<std::string> LinksOf(const Graph& g) {
  std::set<std::string> out;
  for (const Graph::Link& l : g.links()) {
    std::string text = l.src.element + "." + model::PadText(l.src) + " " +
                       l.sink.element + "." + l.sink.name + " " + l.caps;
    for (const auto& [key, value] : l.sink_pad_props) {
      text += " " + key + "=" + value;
    }
    out.insert(std::move(text));
  }
  return out;
}

std::set<std::string> ParametersOf(const Graph& g) {
  std::set<std::string> out;
  for (const Graph::Expose& x : g.exposed()) {
    out.insert(x.name + " " + x.element + "." + x.property);
  }
  return out;
}

void Tell(std::string& words, const std::string& did,
          const std::vector<std::string>& boxes) {
  if (boxes.empty()) return;
  words += (words.empty() ? "" : "; ") + did + " ";
  for (std::size_t i = 0; i < boxes.size() && i < kNamed; ++i) {
    words += (i > 0 ? ", " : "") + boxes[i];
  }
  if (boxes.size() > kNamed) {
    words += " and " + std::to_string(boxes.size() - kNamed) + " more";
  }
}

std::optional<Graph> Read(const std::string& file) {
  const std::optional<std::string> text = os::ReadFile(file);
  if (!text) return std::nullopt;
  auto read = ReadConf(*text);
  if (auto* graph = std::get_if<Graph>(&read)) return std::move(*graph);
  return std::nullopt;
}

}  // namespace

std::string Difference(const Graph& from, const Graph& to) {
  const auto before = BoxesOf(from);
  const auto after = BoxesOf(to);
  std::vector<std::string> added;
  std::vector<std::string> removed;
  std::vector<std::string> changed;
  for (const auto& [name, text] : after) {
    const auto it = before.find(name);
    if (it == before.end()) {
      added.push_back(name);
    } else if (it->second != text) {
      changed.push_back(name);
    }
  }
  for (const auto& [name, text] : before) {
    if (!after.contains(name)) removed.push_back(name);
  }
  std::string words;
  Tell(words, "added", added);
  Tell(words, "removed", removed);
  Tell(words, "changed", changed);
  // With boxes that came or went, that links did too goes without saying.
  if (added.empty() && removed.empty() && LinksOf(from) != LinksOf(to)) {
    words += words.empty() ? "changed the links" : "; changed the links";
  }
  if (ParametersOf(from) != ParametersOf(to)) {
    words +=
        words.empty() ? "changed the parameters" : "; changed the parameters";
  }
  return words.empty() ? "no change on the canvas" : words;
}

std::vector<Moment> Timeline(const std::string& file) {
  std::vector<Moment> out;
  std::optional<Graph> next = Read(file);
  for (Version& v : Versions(file)) {
    std::optional<Graph> graph = Read(v.path);
    std::string then = !graph  ? "this version cannot be read"
                       : !next ? "what came next cannot be read"
                               : Difference(*graph, *next);
    out.push_back({std::move(v), std::move(then)});
    next = std::move(graph);
  }
  return out;
}

}  // namespace gps::doc
