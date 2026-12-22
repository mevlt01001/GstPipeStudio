// diagram.h – what of a document is drawn, and where.
// Secret (C13): which boxes a document has (its elements, then its template
// references), the pad rows of each (a pad only a link names is drawn too),
// which lines join them, and the size of a box no one measured. Where a box
// goes is layoutengine's, or geometry's when some may not move; how big it is,
// the caller's (only it knows its font).
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_DOC_DIAGRAM_DIAGRAM_H_
#define GPS_V3_DOC_DIAGRAM_DIAGRAM_H_

#include <map>
#include <string>
#include <vector>

#include "layoutengine/layoutengine.h"
#include "model/catalog/catalog.h"
#include "model/graph/graph.h"

namespace gps::doc {

// Each box's pads, as the catalog has them: by element name or reference id.
using Pads = std::map<std::string, std::vector<model::PadTemplateInfo>>;

struct DiagramBox {
  std::string id;
  std::vector<model::PadTemplateInfo> pads;
};
struct BoxSize {
  double width = 0;
  double height = 0;
};
inline constexpr BoxSize kUnmeasured{180, 72};

std::vector<DiagramBox> BoxesOf(const model::Graph& graph, const Pads& pads);
// Every box's top left corner; a box without a size has kUnmeasured. kept:
// boxes that stay where they are, the others are placed among them; none: the
// layout places all.
std::map<std::string, layoutengine::Placed> Placement(
    const model::Graph& graph, const std::map<std::string, BoxSize>& sizes,
    const std::map<std::string, layoutengine::Placed>& kept = {});

}  // namespace gps::doc

#endif  // GPS_V3_DOC_DIAGRAM_DIAGRAM_H_
