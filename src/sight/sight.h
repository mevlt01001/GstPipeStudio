// sight.h – which part of a drawing a view shows, and how large.
// Secret: how small a drawing may be shown before only its beginning is, the
// room round it, and that a view moves no further than it must.
// SPDX-License-Identifier: MIT
#ifndef GPS_SIGHT_SIGHT_H_
#define GPS_SIGHT_SIGHT_H_

#include "routing/routing.h"

namespace gps::sight {

struct View {  // in its own pixels
  double width = 0;
  double height = 0;
};
struct Sight {
  double zoom = 1;        // 1: life size
  routing::Point corner;  // what of the drawing is in the view's upper left
};

inline constexpr double kLargest = 3;
inline constexpr double kReadable = 0.6;  // smaller, its words are not read
inline constexpr double kSmallest = 0.25;

// The whole drawing, never larger than life. One that would be smaller than
// `least` is shown from its beginning, in that size.
Sight Whole(const routing::Rect& drawing, const View& view, double least);
bool Sees(const Sight& sight, const View& view, const routing::Rect& part);
// Moved, for all of a part to be seen; one that has no room there from its
// beginning.
Sight Toward(const routing::Rect& part, const View& view, const Sight& now);
// Larger or smaller, and what is at a point of the view stays there.
Sight Zoomed(const Sight& now, double zoom, const routing::Point& still);
// Moved by so many of the view's pixels, no further than the drawing's edge,
// and not at all along a side on which the whole drawing is seen.
Sight Scrolled(const routing::Rect& drawing, const View& view, const Sight& now,
               const routing::Point& by);
// With the corner on a whole pixel of the view: told what it shows and asked to
// show that again, it does not move.
Sight OnPixels(const Sight& sight);

}  // namespace gps::sight

#endif  // GPS_SIGHT_SIGHT_H_
