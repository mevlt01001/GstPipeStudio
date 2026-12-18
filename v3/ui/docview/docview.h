// docview.h – what the canvas and the property form are given of a document.
// Secret (C37, the document's view): which of the catalog's answers a box
// shows (an element's pad templates, a reference's open pads), what a
// selection shows (an element's properties, a reference's parameters, a link's
// caps and its sink pad's properties), and which factories a document needs.
// It asks the catalog that is kept: the window fetches what is missing first.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_DOCVIEW_DOCVIEW_H_
#define GPS_V3_UI_DOCVIEW_DOCVIEW_H_

#include <string>
#include <vector>

#include "doc/library/library.h"
#include "doc/session/session.h"
#include "model/graph/graph.h"
#include "ui/canvas/canvas.h"

namespace gps::ui {

class PropertyForm;

Pads PadsOf(const doc::Session& session, doc::Library& library);
void ShowSelected(PropertyForm& form, const doc::Session& session,
                  doc::Library& library, const Selection& selection);
// Of a graph's elements and of the templates its references open, once each.
std::vector<std::string> FactoriesOf(const doc::Session& session,
                                     const model::Graph& graph);

}  // namespace gps::ui

#endif  // GPS_V3_UI_DOCVIEW_DOCVIEW_H_
