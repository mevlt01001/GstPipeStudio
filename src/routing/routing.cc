// routing.cc – see routing.h. Every way that could do is priced, the cheapest
// taken; straight links first, they have the least choice.
// SPDX-License-Identifier: MIT
#include "routing/routing.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numeric>
#include <utility>
#include <vector>

namespace gps::routing {
namespace {

constexpr double kOut = 14;     // straight out of a box, and into one
constexpr double kClear = 8;    // from a box a link passes
constexpr double kApart = 8;    // between two links side by side
constexpr int kTracks = 6;      // side by side in one gap
constexpr double kLevel = 1;    // less is no corner
constexpr double kCorner = 30;  // what is as bad as so many pixels more
constexpr double kCrossing = 60;
constexpr double kTogether = 150;
constexpr double kThrough = 1e6;  // a box: worse than any number of others

struct Piece {  // level or upright; from the smaller end
  Point a;
  Point b;
  bool Level() const { return a.y == b.y; }
};

Piece Between(Point a, Point b) {
  if (b.x < a.x || b.y < a.y) std::swap(a, b);
  return {a, b};
}

double Shared(double a1, double a2, double b1, double b2) {
  return std::min(a2, b2) - std::max(a1, b1);
}

bool Same(Point a, Point b) { return a.x == b.x && a.y == b.y; }

class Board {
 public:
  explicit Board(const std::vector<Rect>& boxes) : boxes_(boxes) {}

  // The link that is priced and drawn from now on. The branches of one pad may
  // run on one another: they part like a tree.
  void Begin(const Link& link) { link_ = link; }

  // clear: how far from a box it has to stay.
  double Price(Point from, Point to, double clear) const {
    const Piece p = Between(from, to);
    double price = (p.b.x - p.a.x) + (p.b.y - p.a.y);
    for (const Rect& r : boxes_) {
      const double wide =
          Shared(p.a.x, p.b.x, r.x - clear, r.x + r.width + clear);
      const double high =
          Shared(p.a.y, p.b.y, r.y - clear, r.y + r.height + clear);
      if (p.Level() ? (wide > 0 && high >= 0 && p.a.y > r.y - clear &&
                       p.a.y < r.y + r.height + clear)
                    : (high > 0 && wide >= 0 && p.a.x > r.x - clear &&
                       p.a.x < r.x + r.width + clear)) {
        price += kThrough;
      }
    }
    for (const auto& [other, link] : drawn_) {
      if (Same(link.from, link_.from) || Same(link.to, link_.to)) continue;
      if (other.Level() == p.Level()) {
        const double apart = p.Level() ? std::abs(other.a.y - p.a.y)
                                       : std::abs(other.a.x - p.a.x);
        const double along = p.Level()
                                 ? Shared(p.a.x, p.b.x, other.a.x, other.b.x)
                                 : Shared(p.a.y, p.b.y, other.a.y, other.b.y);
        if (apart < kApart && along > -kApart / 2) {
          price += kTogether + std::max(along, 0.0);
        }
      } else if (Shared(p.a.x, p.b.x, other.a.x, other.b.x) >= 0 &&
                 Shared(p.a.y, p.b.y, other.a.y, other.b.y) >= 0) {
        price += kCrossing;
      }
    }
    return price;
  }

  void Draw(const Way& way) {
    for (std::size_t i = 1; i < way.size(); ++i) {
      drawn_.push_back({Between(way[i - 1], way[i]), link_});
    }
  }

  // Heights at which a link may go along: where nothing stands from left to
  // right (between two rows), then close under and over each box.
  std::vector<double> Lanes() const {
    std::vector<const Rect*> down;
    for (const Rect& r : boxes_) down.push_back(&r);
    std::ranges::stable_sort(down, {}, &Rect::y);
    std::vector<double> lanes;
    double bottom = std::numeric_limits<double>::max();
    for (const Rect* r : down) {
      const double middle = std::round((bottom + r->y) / 2);
      for (int k = 0; r->y > bottom && k < kTracks; ++k) {
        lanes.push_back(middle + (k % 2 ? 1 : -1) * ((k + 1) / 2) * kApart);
      }
      bottom = r == down.front() ? r->y + r->height
                                 : std::max(bottom, r->y + r->height);
    }
    for (const Rect& r : boxes_) {
      for (int k = 0; k < kTracks; ++k) {
        const double away = kClear + kApart / 2 + k * kApart;
        lanes.push_back(r.y - away);
        lanes.push_back(r.y + r.height + away);
      }
    }
    std::vector<double> once;
    for (double lane : lanes) {
      if (std::ranges::find(once, lane) == once.end()) once.push_back(lane);
    }
    return once;
  }

 private:
  struct Drawn {
    Piece piece;
    Link link;
  };
  const std::vector<Rect>& boxes_;
  Link link_;
  std::vector<Drawn> drawn_;
};

struct Priced {
  double price = std::numeric_limits<double>::max();
  Way way;
};

// Across, down or up, across.
void TryTwoCorners(const Board& board, const Link& l, Priced& best) {
  const double first = l.from.x + kOut;
  const double last = l.to.x - kOut;
  if (first > last) return;
  const double middle = std::round((first + last) / 2);
  std::vector<double> tracks = {middle};
  for (int k = 1; k < kTracks; ++k) {
    tracks.push_back(middle - k * kApart);
    tracks.push_back(middle + k * kApart);
  }
  for (int k = 0; k < kTracks; ++k) {
    tracks.push_back(first + k * kApart);
    tracks.push_back(last - k * kApart);
  }
  for (double x : tracks) {
    if (x < first || x > last) continue;
    const Point down{x, l.from.y};
    const Point up{x, l.to.y};
    const double price = 2 * kCorner + board.Price(l.from, down, 0) +
                         board.Price(down, up, kClear) +
                         board.Price(up, l.to, 0);
    if (price < best.price) best = {price, {l.from, down, up, l.to}};
  }
}

// Out, down or up to a lane, along it, down or up, in: round what is between,
// or back to a box behind.
void TryFourCorners(const Board& board, const Link& l,
                    std::vector<double> lanes, Priced& best) {
  struct End {
    double price = std::numeric_limits<double>::max();
    double x = 0;
  };
  // dir: 1 leaves the box to the right, -1 comes to it from the left.
  const auto cheapest = [&](Point at, double dir, double lane) {
    End end;
    for (int k = 0; k < kTracks; ++k) {
      const double x = at.x + dir * (kOut + k * kApart);
      const double price = board.Price(at, {x, at.y}, 0) +
                           board.Price({x, at.y}, {x, lane}, kClear);
      if (price < end.price) end = {price, x};
    }
    return end;
  };
  // The nearest lanes first: a large graph has thousands, and most need no look
  // at all, or one along the lane alone.
  const auto least = [&](double lane) {
    return 4 * kCorner + std::abs(lane - l.from.y) + std::abs(lane - l.to.y);
  };
  std::ranges::stable_sort(lanes, {}, least);
  for (double lane : lanes) {
    if (least(lane) >= best.price) break;
    if (least(lane) + board.Price({l.from.x + kOut, lane},
                                  {l.to.x - kOut, lane}, kClear) >=
        best.price) {
      continue;
    }
    const End out = cheapest(l.from, 1, lane);
    const End in = cheapest(l.to, -1, lane);
    const Point a{out.x, lane};
    const Point b{in.x, lane};
    const double price =
        4 * kCorner + out.price + in.price + board.Price(a, b, kClear);
    if (price < best.price) {
      best = {price, {l.from, {out.x, l.from.y}, a, b, {in.x, l.to.y}, l.to}};
    }
  }
}

}  // namespace

std::vector<Way> Ways(const std::vector<Rect>& boxes,
                      const std::vector<Link>& links) {
  Board board(boxes);
  const std::vector<double> lanes = board.Lanes();
  std::vector<std::size_t> order(links.size());
  std::iota(order.begin(), order.end(), std::size_t{0});
  std::ranges::stable_sort(order, {}, [&](std::size_t i) {
    const Link& l = links[i];
    const double back = l.to.x < l.from.x ? kThrough : 0;
    return std::pair{back + std::abs(l.to.y - l.from.y), l.to.x - l.from.x};
  });
  std::vector<Way> ways(links.size());
  for (std::size_t i : order) {
    const Link& l = links[i];
    board.Begin(l);
    Priced best;
    if (std::abs(l.to.y - l.from.y) < kLevel && l.to.x > l.from.x) {
      best = {board.Price(l.from, {l.to.x, l.from.y}, 0), {l.from, l.to}};
    }
    if (best.price >= kThrough) TryTwoCorners(board, l, best);
    if (best.price >= kThrough) TryFourCorners(board, l, lanes, best);
    if (best.way.empty()) best.way = {l.from, l.to};  // one box, no lane
    board.Draw(best.way);
    ways[i] = std::move(best.way);
  }
  return ways;
}

Point MiddleOf(const Way& way) {
  if (way.empty()) return {};
  Point middle{(way.front().x + way.back().x) / 2,
               (way.front().y + way.back().y) / 2};
  double longest = -1;
  for (std::size_t i = 1; i < way.size(); ++i) {
    const Point& a = way[i - 1];
    const Point& b = way[i];
    if (a.y == b.y && std::abs(b.x - a.x) > longest) {
      longest = std::abs(b.x - a.x);
      middle = {(a.x + b.x) / 2, a.y};
    }
  }
  return middle;
}

}  // namespace gps::routing
