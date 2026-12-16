// conffile.h – turns .conf text into a Graph and a Graph into .conf text.
// Secret (C20): the text syntax. v3 reads and writes v2's format (version=1)
// unchanged: sections [gstpipestudio], [element:<name>], [link:<n>],
// [expose:<name>], [template:<id>]; key=value lines with \\, \n and \r escaped;
// '#' starts a comment; unknown sections and keys (old x=, y= included) are
// ignored.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_DOC_CONFFILE_CONFFILE_H_
#define GPS_V3_DOC_CONFFILE_CONFFILE_H_

#include <string>
#include <string_view>
#include <variant>

#include "model/graph/graph.h"
#include "model/padkey/padkey.h"

namespace gps::doc {

struct ConfError {
  int line = 0;  // 1-based line of the problem
  std::string message;
  std::string text() const {
    return "line " + std::to_string(line) + ": " + message;
  }
};

std::variant<model::Graph, ConfError> ReadConf(std::string_view text);
std::string WriteConf(const model::Graph& graph);

}  // namespace gps::doc

#endif  // GPS_V3_DOC_CONFFILE_CONFFILE_H_
