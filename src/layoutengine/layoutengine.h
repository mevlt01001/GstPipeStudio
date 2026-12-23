// layoutengine.h – where each box of a graph is drawn.
// Secret: the layout algorithm (layers from left to right).
// SPDX-License-Identifier: MIT
#ifndef GPS_LAYOUTENGINE_LAYOUTENGINE_H_
#define GPS_LAYOUTENGINE_LAYOUTENGINE_H_

#include <map>
#include <string>
#include <vector>

namespace gps::layoutengine {

// The gaps between boxes: from one to what it leads to, and to the one
// below.
inline constexpr double kBetweenLayers = 110;  // a link's words fit
inline constexpr double kBetweenBoxes = 40;

// The caller measures a box: only it knows how wide its text is.
struct Box {
  std::string id;
  double width = 0;
  double height = 0;
};
struct Edge {
  std::string from;
  std::string to;
};
struct Placed {  // the top left corner
  double x = 0;
  double y = 0;
};

// Every box, placed; an edge of an unknown box, or one that closes a loop, is
// left out. The same input gives the same places.
std::map<std::string, Placed> LayOut(const std::vector<Box>& boxes,
                                     const std::vector<Edge>& edges);

}  // namespace gps::layoutengine

#endif  // GPS_LAYOUTENGINE_LAYOUTENGINE_H_
