// sight.cc – see sight.h.
// SPDX-License-Identifier: MIT
#include "sight/sight.h"

#include <algorithm>
#include <cmath>

#include "routing/routing.h"

namespace gps::sight {
namespace {

constexpr double kRound = 24;  // the room round the drawing, in the view
constexpr double kHigh = 0.4;  // of the free height, what is above it: a
                               // little over the middle, where one looks

// Where a view of this length begins on one that long: share of what is free
// goes before it; one that does not fit is seen from its beginning.
double Begin(double at, double length, double view, double share) {
  const double free = view - length;
  return at - std::max(free * share, 0.0);
}

// Moved along one side, for from..to to be seen.
double Shifted(double corner, double view, double from, double to) {
  if (to > corner + view) corner = to - view;
  return std::min(corner, from);
}

double Scrolled(double corner, double view, double from, double to, double by) {
  if (from >= corner && to <= corner + view) return corner;
  return std::clamp(corner + by, std::min(corner, from),
                    std::max(corner, to - view));
}

}  // namespace

Sight Whole(const routing::Rect& drawing, const View& view, double least) {
  const double wide = view.width - (2 * kRound);
  const double high = view.height - (2 * kRound);
  double zoom = 1;
  if (drawing.width > 0) zoom = std::min(zoom, wide / drawing.width);
  if (drawing.height > 0) zoom = std::min(zoom, high / drawing.height);
  zoom = std::max(zoom, least);
  const double round = kRound / zoom;
  return {zoom,
          {Begin(drawing.x, drawing.width, wide / zoom, 1.0 / 2) - round,
           Begin(drawing.y, drawing.height, high / zoom, kHigh) - round}};
}

bool Sees(const Sight& sight, const View& view, const routing::Rect& part) {
  return part.x >= sight.corner.x && part.y >= sight.corner.y &&
         part.x + part.width <= sight.corner.x + (view.width / sight.zoom) &&
         part.y + part.height <= sight.corner.y + (view.height / sight.zoom);
}

Sight Toward(const routing::Rect& part, const View& view, const Sight& now) {
  const double round = kRound / now.zoom;
  return {now.zoom,
          {Shifted(now.corner.x, view.width / now.zoom, part.x - round,
                   part.x + part.width + round),
           Shifted(now.corner.y, view.height / now.zoom, part.y - round,
                   part.y + part.height + round)}};
}

Sight Zoomed(const Sight& now, double zoom, const routing::Point& still) {
  const double to = std::clamp(zoom, kSmallest, kLargest);
  const double less = (1 / now.zoom) - (1 / to);
  return {to,
          {now.corner.x + (still.x * less), now.corner.y + (still.y * less)}};
}

Sight Scrolled(const routing::Rect& drawing, const View& view, const Sight& now,
               const routing::Point& by) {
  const double round = kRound / now.zoom;
  return {now.zoom,
          {Scrolled(now.corner.x, view.width / now.zoom, drawing.x - round,
                    drawing.x + drawing.width + round, by.x / now.zoom),
           Scrolled(now.corner.y, view.height / now.zoom, drawing.y - round,
                    drawing.y + drawing.height + round, by.y / now.zoom)}};
}

Sight OnPixels(const Sight& sight) {
  return {sight.zoom,
          {std::round(sight.corner.x * sight.zoom) / sight.zoom,
           std::round(sight.corner.y * sight.zoom) / sight.zoom}};
}

}  // namespace gps::sight
