// diagram.cc – see diagram.h.
// SPDX-License-Identifier: MIT
#include "doc/diagram/diagram.h"

#include <map>
#include <string>
#include <vector>

#include "geometry/geometry.h"
#include "layoutengine/layoutengine.h"
#include "model/catalog/catalog.h"
#include "model/graph/graph.h"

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

std::map<std::string, layoutengine::Placed> Placement(
    const model::Graph& graph, const std::map<std::string, BoxSize>& sizes,
    const std::map<std::string, layoutengine::Placed>& kept) {
  std::vector<layoutengine::Box> boxes;
  for (const std::string& id : Ids(graph)) {
    const auto it = sizes.find(id);
    const BoxSize size = it == sizes.end() ? kUnmeasured : it->second;
    boxes.push_back({id, size.width, size.height});
  }
  std::vector<layoutengine::Edge> edges;
  for (const auto& l : graph.links()) {
    edges.push_back({l.src.element, l.sink.element});
  }
  return kept.empty() ? layoutengine::LayOut(boxes, edges)
                      : geometry::FillIn(boxes, edges, kept);
}

}  // namespace gps::doc
