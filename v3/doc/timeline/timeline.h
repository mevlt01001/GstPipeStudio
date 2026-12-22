// timeline.h – the earlier versions of a document, each with what was done
// next.
// Secret (C68): how two documents are compared (box by box, by name; then what
// joins them) and in which words the difference is told, short enough for a
// row of a list. Where versions are kept is doc.versions'.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_DOC_TIMELINE_TIMELINE_H_
#define GPS_V3_DOC_TIMELINE_TIMELINE_H_

#include <string>
#include <vector>

#include "doc/versions/versions.h"
#include "model/graph/graph.h"

namespace gps::doc {

// "added queue_3; changed nvinfer_1"; "no change on the canvas".
std::string Difference(const model::Graph& from, const model::Graph& to);

struct Moment {
  Version version;
  std::string then;  // what the save that went over it did, or why it is not
                     // known (it cannot be read)
};
// Newest first; the newest is compared with the file as it is.
std::vector<Moment> Timeline(const std::string& file);

}  // namespace gps::doc

#endif  // GPS_V3_DOC_TIMELINE_TIMELINE_H_
