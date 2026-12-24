// routing.h – which way a link runs between placed boxes.
// Secret: the shapes a way may have (right angles, at most four corners) and
// what makes one better than another: short, few corners, round the boxes, and
// apart from the links that are there already, but for those of the same pad.
// SPDX-License-Identifier: MIT
#ifndef GPS_ROUTING_ROUTING_H_
#define GPS_ROUTING_ROUTING_H_

#include <vector>

namespace gps::routing {

struct Point {
  double x = 0;
  double y = 0;
};
struct Rect {
  double x = 0;
  double y = 0;
  double width = 0;
  double height = 0;
};
struct Link {
  Point from;  // on its box's right side: it leaves to the right
  Point to;    // on its box's left side: it arrives from the left
};
using Way = std::vector<Point>;  // the beginning, each corner, the end

// Each link's way, in the links' order. The same input gives the same ways.
std::vector<Way> Ways(const std::vector<Rect>& boxes,
                      const std::vector<Link>& links);

// Where words about a link are read: the middle of its longest level piece.
Point MiddleOf(const Way& way);

}  // namespace gps::routing

#endif  // GPS_ROUTING_ROUTING_H_
