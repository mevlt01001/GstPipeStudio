// diagram.h – what of a document is drawn, and where.
// Secret: which boxes a document has (its elements, then its template
// references), the pad rows of each (a pad only a link names is drawn too),
// which lines join them, and the size of a box no one measured. Where a box
// goes is layoutengine's, or geometry's when some may not move; which way a
// line runs, routing's; how big a box is, the caller's (only it knows its
// font).
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_DIAGRAM_DIAGRAM_H_
#define GPS_DOC_DIAGRAM_DIAGRAM_H_

#include <map>
#include <string>
#include <vector>

#include "layoutengine/layoutengine.h"
#include "model/catalog/catalog.h"
#include "model/graph/graph.h"
#include "routing/routing.h"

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
  // How far below the box's top each pad is, by its name in DiagramBox: links
  // are brought to one height there. One that is not said: the box's middle.
  std::map<std::string, double> pads = {};
};
inline constexpr double kUnmeasuredWidth = 180;
inline constexpr double kUnmeasuredHeight = 72;

std::vector<DiagramBox> BoxesOf(const model::Graph& graph, const Pads& pads);
// A box without a size has the unmeasured one.
BoxSize SizeOf(const std::map<std::string, BoxSize>& sizes,
               const std::string& box);
// Every box's top left corner. kept: boxes that stay where they are, the others
// are placed among them; none: the layout places all, in rows no wider than
// width (0: one row, however long).
std::map<std::string, layoutengine::Placed> Placement(
    const model::Graph& graph, const std::map<std::string, BoxSize>& sizes,
    const std::map<std::string, layoutengine::Placed>& kept = {},
    double width = 0);
// The way of each of the graph's links, in their order, between boxes that
// stand at places; nothing for one whose box has no place.
std::vector<routing::Way> WaysOf(
    const model::Graph& graph, const std::map<std::string, BoxSize>& sizes,
    const std::map<std::string, layoutengine::Placed>& places);

}  // namespace gps::doc

#endif  // GPS_DOC_DIAGRAM_DIAGRAM_H_
