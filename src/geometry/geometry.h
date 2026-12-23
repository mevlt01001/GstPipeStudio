// geometry.h – where a box goes among those that are already placed.
// Secret (C44): the free place a new box gets when the others may not move:
// beside what it is linked to, below what is in the way.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_GEOMETRY_GEOMETRY_H_
#define GPS_V3_GEOMETRY_GEOMETRY_H_

#include <map>
#include <string>
#include <vector>

#include "layoutengine/layoutengine.h"

namespace gps::geometry {

// Every box's top left corner. One in kept is where it says; the others are
// placed one by one: right of what leads to it, left of what it leads to, or
// below everything; never on another. A kept one that is no box is ignored.
std::map<std::string, layoutengine::Placed> FillIn(
    const std::vector<layoutengine::Box>& boxes,
    const std::vector<layoutengine::Edge>& edges,
    const std::map<std::string, layoutengine::Placed>& kept);

}  // namespace gps::geometry

#endif  // GPS_V3_GEOMETRY_GEOMETRY_H_
