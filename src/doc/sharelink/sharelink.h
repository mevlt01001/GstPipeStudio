// sharelink.h – a pipeline as a web address, and back.
// Secret: the address, and how a pipeline's .conf text is packed into the part
// behind its "#", which a browser sends to nobody.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_SHARELINK_SHARELINK_H_
#define GPS_DOC_SHARELINK_SHARELINK_H_

#include <string>
#include <variant>

#include "model/graph/graph.h"

namespace gps::doc {

// The page that draws the pipeline, with the pipeline in it. Its template
// references are to be opened first: whoever gets the link has no templates.
std::string LinkTo(const model::Graph& graph);

// A link made by LinkTo, or only its end, from the "#" on.
bool IsLink(const std::string& text);
// The string says why not, and what to do.
std::variant<model::Graph, std::string> FromLink(const std::string& link);

}  // namespace gps::doc

#endif  // GPS_DOC_SHARELINK_SHARELINK_H_
