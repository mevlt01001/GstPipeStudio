// geometry.cc – see geometry.h.
// SPDX-License-Identifier: MIT
#include "geometry/geometry.h"

#include <algorithm>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "layoutengine/layoutengine.h"

namespace gps::geometry {
namespace {

using layoutengine::Box;
using layoutengine::Edge;
using layoutengine::kBetweenBoxes;
using layoutengine::kBetweenLayers;
using layoutengine::Placed;

// The boxes placed so far.
class Table {
 public:
  explicit Table(const std::vector<Box>& boxes) {
    for (const Box& b : boxes) boxes_[b.id] = b;
  }

  void Put(const std::string& id, Placed at) {
    if (boxes_.contains(id)) placed_[id] = at;
  }
  bool Has(const std::string& id) const { return placed_.contains(id); }

  // Beside the placed ones it is linked to; nullopt: to none.
  std::optional<Placed> Beside(const Box& box,
                               const std::vector<Edge>& edges) const {
    std::optional<Placed> after;
    std::optional<Placed> before;
    for (const Edge& e : edges) {
      if (e.to == box.id && Has(e.from)) {
        const Placed at = placed_.at(e.from);
        const double x = at.x + boxes_.at(e.from).width + kBetweenLayers;
        if (!after || x > after->x) after = Placed{x, at.y};
      } else if (e.from == box.id && Has(e.to)) {
        const Placed at = placed_.at(e.to);
        const double x = at.x - kBetweenLayers - box.width;
        if (!before || x < before->x) before = Placed{x, at.y};
      }
    }
    if (after && before) {
      // In a branch: on its height, not on that of what branches.
      const auto from = std::ranges::find_if(
          edges, [&](const Edge& e) { return e.to == box.id && Has(e.from); });
      const auto ways = std::ranges::count(edges, from->from, &Edge::from);
      if (ways > 1) after->y = before->y;
    }
    return after ? after : before;
  }

  Placed Below() const {
    if (placed_.empty()) return {};
    Placed at = placed_.begin()->second;
    for (const auto& [id, p] : placed_) {
      at.x = std::min(at.x, p.x);
      at.y = std::max(at.y, p.y + boxes_.at(id).height + kBetweenBoxes);
    }
    return at;
  }

  // Down from at, until nothing is in the way.
  Placed Free(const Box& box, Placed at) const {
    for (bool moved = true; moved;) {
      moved = false;
      for (const auto& [id, p] : placed_) {
        const Box& other = boxes_.at(id);
        const bool beside =
            at.x >= p.x + other.width || p.x >= at.x + box.width;
        if (beside || at.y >= p.y + other.height || p.y >= at.y + box.height) {
          continue;
        }
        at.y = p.y + other.height + kBetweenBoxes;
        moved = true;
      }
    }
    return at;
  }

  const std::map<std::string, Placed>& Places() const { return placed_; }

 private:
  std::map<std::string, Box> boxes_;
  std::map<std::string, Placed> placed_;
};

}  // namespace

std::map<std::string, Placed> FillIn(
    const std::vector<Box>& boxes, const std::vector<Edge>& edges,
    const std::map<std::string, Placed>& kept) {
  Table table(boxes);
  for (const auto& [id, at] : kept) table.Put(id, at);
  std::vector<Box> left;
  for (const Box& b : boxes) {
    if (!table.Has(b.id)) left.push_back(b);
  }
  // One linked to a placed one first: a chain grows from what is there.
  while (!left.empty()) {
    auto next = left.begin();
    std::optional<Placed> at;
    for (auto it = left.begin(); it != left.end() && !at; ++it) {
      at = table.Beside(*it, edges);
      if (at) next = it;
    }
    table.Put(next->id, table.Free(*next, at ? *at : table.Below()));
    left.erase(next);
  }
  return table.Places();
}

}  // namespace gps::geometry
