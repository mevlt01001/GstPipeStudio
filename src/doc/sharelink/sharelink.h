// sharelink.h – a pipeline as a web address, and back.
// Secret: the address, and how a pipeline's .conf text is packed into the part
// behind its "#", which a browser sends to nobody.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_SHARELINK_SHARELINK_H_
#define GPS_DOC_SHARELINK_SHARELINK_H_

#include <string>
#include <variant>
#include <vector>

#include "model/graph/graph.h"

namespace gps::doc {

struct SharedLink {
  std::string url;  // of the page that draws the pipeline, with it in it
  std::vector<std::string> left_out;  // what is private (doc.privacy)
};
// Template references are to be opened first: whoever gets the link has no
// templates. home: this user's own folder.
SharedLink LinkTo(const model::Graph& graph, const std::string& home = "");

// A link made by LinkTo, or only its end, from the "#" on.
bool IsLink(const std::string& text);
// The string says why not, and what to do.
std::variant<model::Graph, std::string> FromLink(const std::string& link);

}  // namespace gps::doc

#endif  // GPS_DOC_SHARELINK_SHARELINK_H_
