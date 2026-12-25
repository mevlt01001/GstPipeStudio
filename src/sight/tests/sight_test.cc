// sight_test.cc – a drawing shown whole, or from its beginning when it would be
// too small to read; moved no further than it must; zoomed round a point.
// SPDX-License-Identifier: MIT
#include "sight/sight.h"

#include <cmath>

#include "routing/routing.h"
#include "testing/check.h"

using gps::routing::Rect;
using gps::sight::Sees;
using gps::sight::Sight;
using gps::sight::View;

namespace {

bool Near(double a, double b) { return std::abs(a - b) < 0.01; }

}  // namespace

int main() {
  const View view{1000, 600};

  // What fits is seen as large as life, in the middle, a little high.
  const Rect small{0, 0, 400, 100};
  Sight s = gps::sight::Whole(small, view, gps::sight::kReadable);
  GPS_CHECK_EQ(s.zoom, 1);
  GPS_CHECK(Near(s.corner.x, -300));
  GPS_CHECK(s.corner.y < 0 && -s.corner.y < (600 - 100) / 2.0);
  GPS_CHECK(Sees(s, view, small));

  // What is too large gets smaller, until it is all seen …
  const Rect large{0, 0, 1200, 300};
  s = gps::sight::Whole(large, view, gps::sight::kReadable);
  GPS_CHECK(s.zoom < 1 && s.zoom >= gps::sight::kReadable);
  GPS_CHECK(Sees(s, view, large));

  // … but never too small to read: then its beginning is seen, …
  const Rect huge{10, 20, 9000, 300};
  s = gps::sight::Whole(huge, view, gps::sight::kReadable);
  GPS_CHECK_EQ(s.zoom, gps::sight::kReadable);
  GPS_CHECK(Sees(s, view, {10, 20, 156, 80}) && !Sees(s, view, huge));
  // … unless all of it is asked for.
  s = gps::sight::Whole(huge, view, 0);
  GPS_CHECK(Sees(s, view, huge));

  // Toward a part: not at all when it is seen, else as little as it must.
  const Sight now{1, {0, 0}};
  const Sight same = Toward({100, 100, 156, 80}, view, now);
  GPS_CHECK(Near(same.corner.x, 0) && Near(same.corner.y, 0));
  const Rect right{900, 100, 156, 80};
  s = Toward(right, view, now);
  GPS_CHECK(Sees(s, view, right) && Near(s.corner.y, 0) && s.corner.x < 100);
  // A narrower view, something lies over its right side: a little further.
  const Sight covered = Toward(right, {688, 600}, now);
  GPS_CHECK(Near(covered.corner.x - s.corner.x, 312));
  // More than it has room for: from its beginning.
  s = Toward(huge, view, {1, {500, 500}});
  GPS_CHECK(s.corner.x < 10 && s.corner.y < 20);

  // The point under the mouse stays; there is an end to it.
  s = gps::sight::Zoomed({1, {100, 50}}, 2, {200, 100});
  GPS_CHECK(Near(s.corner.x + (200 / s.zoom), 300) &&
            Near(s.corner.y + (100 / s.zoom), 150));
  GPS_CHECK_EQ(Zoomed(s, 100, {}).zoom, gps::sight::kLargest);
  GPS_CHECK_EQ(Zoomed(s, 0.01, {}).zoom, gps::sight::kSmallest);

  // Scrolled: to the drawing's end and no further, and only where some of it
  // is not seen.
  const Rect tall{0, 0, 500, 2000};
  s = Scrolled(tall, view, Sight{1, {-100, -24}}, {50, 80});
  GPS_CHECK(Near(s.corner.x, -100) && Near(s.corner.y, 56));
  s = Scrolled(tall, view, s, {0, 9000});
  GPS_CHECK(s.corner.y + 600 >= 2000 && s.corner.y + 600 < 2050);
  s = Scrolled(tall, view, s, {0, -9000});
  GPS_CHECK(s.corner.y <= 0 && s.corner.y > -50);

  // On whole pixels, and there it stays.
  s = gps::sight::OnPixels({0.5, {10.3, -7.9}});
  GPS_CHECK(Near(s.corner.x, 10) && Near(s.corner.y, -8));
  GPS_CHECK(Near(OnPixels(s).corner.x, 10) && Near(OnPixels(s).corner.y, -8));
  return gps::testing::Finish("sight_test");
}
