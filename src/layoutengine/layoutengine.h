// layoutengine.h – where each box of a graph is drawn.
// Secret: the layout algorithm (layers from left to right, broken into rows
// where they get too wide, sorted until few links cross, and moved until the
// links lie straight).
// SPDX-License-Identifier: MIT
#ifndef GPS_LAYOUTENGINE_LAYOUTENGINE_H_
#define GPS_LAYOUTENGINE_LAYOUTENGINE_H_

#include <map>
#include <string>
#include <vector>

namespace gps::layoutengine {

// The gaps between boxes: from one to what it leads to, to the one below, and
// to the next row.
inline constexpr double kBetweenLayers = 88;  // a link's words fit
inline constexpr double kBetweenBoxes = 40;
inline constexpr double kBetweenRows = 64;

// The caller measures a box: only it knows how wide its text is.
struct Box {
  std::string id;
  double width = 0;
  double height = 0;
};
struct Edge {
  std::string from;
  std::string to;
  // How far below its box's top it leaves, and arrives: these are brought to
  // one height.
  double from_y = 0;
  double to_y = 0;
};
struct Placed {  // the top left corner
  double x = 0;
  double y = 0;
};

// Every box, placed; an edge of an unknown box, or one that closes a loop, is
// left out. width: what the boxes may take from left to right, a longer chain
// goes on in a row below; 0: it goes on to the right, however long. The same
// input gives the same places.
std::map<std::string, Placed> LayOut(const std::vector<Box>& boxes,
                                     const std::vector<Edge>& edges,
                                     double width = 0);

}  // namespace gps::layoutengine

#endif  // GPS_LAYOUTENGINE_LAYOUTENGINE_H_
