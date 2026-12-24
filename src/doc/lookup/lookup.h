// lookup.h – the boxes of a document that fit what is typed.
// Secret: what of a box is looked through: its name, its factory or its
// template, and every value that was set in it.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_LOOKUP_LOOKUP_H_
#define GPS_DOC_LOOKUP_LOOKUP_H_

#include <string>
#include <string_view>
#include <vector>

#include "model/graph/graph.h"

namespace gps::doc {

// In the document's order; none when nothing is typed.
std::vector<std::string> LookUp(const model::Graph& graph,
                                std::string_view typed);

}  // namespace gps::doc

#endif  // GPS_DOC_LOOKUP_LOOKUP_H_
