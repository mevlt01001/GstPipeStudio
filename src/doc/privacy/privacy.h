// privacy.h – takes out of a pipeline what is its owner's alone.
// Secret: what is private (who one is in an address, a stream's key, what is a
// secret by its name in a property, an address, a header or JSON, where one
// keeps one's files) and what stands in its place. In doubt it is private:
// better a harmless word too many taken out than a password shown.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_PRIVACY_PRIVACY_H_
#define GPS_DOC_PRIVACY_PRIVACY_H_

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "model/graph/graph.h"

namespace gps::doc {

// A pipeline that others may see.
struct Shareable {
  model::Graph graph;
  // "the password in rtspsrc_0's location"; none: there was nothing private.
  std::vector<std::string> taken_out;
};
// Of a path under a home folder its last name is left. home: this user's own,
// where it is known; any other is known by its place.
Shareable WithoutPrivate(const model::Graph& graph,
                         const std::string& home = "");

// Any text, a log's line too, without its passwords, keys and tokens.
std::string WithoutSecrets(const std::string& text);
// How long the home folder's path is that begins at text[at], "/home/ana"; 0:
// none begins there.
std::size_t HomeFolderAt(std::string_view text, std::size_t at,
                         std::string_view home = "");

}  // namespace gps::doc

#endif  // GPS_DOC_PRIVACY_PRIVACY_H_
