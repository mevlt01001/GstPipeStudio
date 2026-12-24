// picture.h – a pipeline drawn as an SVG text.
// Secret: what a picture shows of a pipeline (the window's boxes, without what
// is there to be pressed and with the properties that were set), how text stays
// in its box without a font to measure it by, and how light and dark go into
// one text. Where a box goes is doc.diagram's.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_PICTURE_PICTURE_H_
#define GPS_DOC_PICTURE_PICTURE_H_

#include <map>
#include <string>

#include "model/graph/graph.h"
#include "model/padkey/padkey.h"

namespace gps::doc {

// kBoth: light or dark, as the computer it is looked at on.
enum class PictureScheme { kBoth, kLight, kDark };

// The whole of the SVG: it needs no other file, and nothing of the document can
// break it. The same pipeline gives the same text. flows: the caps each link
// carried, where that is known (FlowsOf); on another link stand those it asks
// for.
std::string PictureOf(const model::Graph& graph,
                      const std::map<model::SrcPadKey, std::string>& flows = {},
                      PictureScheme scheme = PictureScheme::kBoth);

}  // namespace gps::doc

#endif  // GPS_DOC_PICTURE_PICTURE_H_
