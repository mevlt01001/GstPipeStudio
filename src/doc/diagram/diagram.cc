// diagram.cc – see diagram.h.
// SPDX-License-Identifier: MIT
#include "doc/diagram/diagram.h"

#include <cstddef>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "geometry/geometry.h"
#include "layoutengine/layoutengine.h"
#include "model/catalog/catalog.h"
#include "model/graph/graph.h"
#include "routing/routing.h"

namespace gps::doc {
namespace {

std::vector<std::string> Ids(const model::Graph& graph) {
  std::vector<std::string> ids;
  for (const auto& e : graph.elements()) ids.push_back(e.name);
  for (const auto& t : graph.templates()) {
    if (graph.IsReference(t)) ids.push_back(t.id);
  }
  return ids;
}

void Ensure(std::vector<DiagramBox>& boxes, const std::string& box,
            const std::string& pad, bool is_src) {
  for (DiagramBox& b : boxes) {
    if (b.id != box) continue;
    for (const auto& p : b.pads) {
      if (p.name == pad && p.is_src == is_src) return;
    }
    model::PadTemplateInfo added;
    added.name = pad;
    added.is_src = is_src;
    b.pads.push_back(added);
    return;
  }
}

double Down(const BoxSize& size, const std::string& pad) {
  const auto it = size.pads.find(pad);
  return it == size.pads.end() ? size.height / 2 : it->second;
}

}  // namespace

std::vector<DiagramBox> BoxesOf(const model::Graph& graph, const Pads& pads) {
  std::vector<DiagramBox> boxes;
  for (const std::string& id : Ids(graph)) {
    const auto it = pads.find(id);
    boxes.push_back({id, it == pads.end()
                             ? std::vector<model::PadTemplateInfo>{}
                             : it->second});
  }
  for (const auto& l : graph.links()) {
    Ensure(boxes, l.src.element, l.src.template_name, true);
    Ensure(boxes, l.sink.element, l.sink.name, false);
  }
  return boxes;
}

BoxSize SizeOf(const std::map<std::string, BoxSize>& sizes,
               const std::string& box) {
  const auto it = sizes.find(box);
  return it == sizes.end() ? BoxSize{kUnmeasuredWidth, kUnmeasuredHeight, {}}
                           : it->second;
}

std::map<std::string, layoutengine::Placed> Placement(
    const model::Graph& graph, const std::map<std::string, BoxSize>& sizes,
    const std::map<std::string, layoutengine::Placed>& kept, double width) {
  std::vector<layoutengine::Box> boxes;
  for (const std::string& id : Ids(graph)) {
    const BoxSize size = SizeOf(sizes, id);
    boxes.push_back({id, size.width, size.height});
  }
  std::vector<layoutengine::Edge> edges;
  for (const auto& l : graph.links()) {
    edges.push_back({l.src.element, l.sink.element,
                     Down(SizeOf(sizes, l.src.element), l.src.template_name),
                     Down(SizeOf(sizes, l.sink.element), l.sink.name)});
  }
  return kept.empty() ? layoutengine::LayOut(boxes, edges, width)
                      : geometry::FillIn(boxes, edges, kept);
}

std::vector<routing::Way> WaysOf(
    const model::Graph& graph, const std::map<std::string, BoxSize>& sizes,
    const std::map<std::string, layoutengine::Placed>& places) {
  std::vector<routing::Rect> boxes;
  for (const auto& [id, at] : places) {
    const BoxSize size = SizeOf(sizes, id);
    boxes.push_back({at.x, at.y, size.width, size.height});
  }
  std::vector<routing::Link> links;
  std::vector<std::size_t> of;  // the graph's number of each
  for (std::size_t i = 0; i < graph.links().size(); ++i) {
    const model::Graph::Link& l = graph.links()[i];
    const auto from = places.find(l.src.element);
    const auto to = places.find(l.sink.element);
    if (from == places.end() || to == places.end()) continue;
    const BoxSize src = SizeOf(sizes, l.src.element);
    links.push_back(
        {{from->second.x + src.width,
          from->second.y + Down(src, l.src.template_name)},
         {to->second.x,
          to->second.y + Down(SizeOf(sizes, l.sink.element), l.sink.name)}});
    of.push_back(i);
  }
  std::vector<routing::Way> found = routing::Ways(boxes, links);
  std::vector<routing::Way> ways(graph.links().size());
  for (std::size_t i = 0; i < of.size(); ++i) ways[of[i]] = std::move(found[i]);
  return ways;
}

}  // namespace gps::doc
