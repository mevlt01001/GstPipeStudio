// arrangement.cc – see arrangement.h.
// SPDX-License-Identifier: MIT
#include "doc/arrangement/arrangement.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "doc/diagram/diagram.h"
#include "layoutengine/layoutengine.h"
#include "model/graph/graph.h"

namespace gps::doc {
namespace {

using layoutengine::Placed;

// The kept boxes that go with first when it steps aside by dx: those it leads
// to, and those they would come upon; none that is further left than first.
std::set<std::string> Following(const std::string& first, double dx,
                                const model::Graph& graph,
                                const std::map<std::string, BoxSize>& sizes,
                                const Places& kept) {
  const double from = kept.at(first).x;
  auto meets = [&](const std::string& moved, const std::string& other) {
    const Placed a = kept.at(moved), b = kept.at(other);
    const BoxSize as = SizeOf(sizes, moved), bs = SizeOf(sizes, other);
    return a.x + dx < b.x + bs.width + layoutengine::kBetweenBoxes &&
           b.x < a.x + dx + as.width + layoutengine::kBetweenBoxes &&
           a.y < b.y + bs.height && b.y < a.y + as.height;
  };
  std::set<std::string> out{first};
  std::vector<std::string> next{first};
  while (!next.empty()) {
    const std::string box = next.back();
    next.pop_back();
    for (const DiagramBox& b : BoxesOf(graph, {})) {
      const auto at = kept.find(b.id);
      if (at == kept.end() || at->second.x < from || out.contains(b.id)) {
        continue;
      }
      const bool led_to =
          std::ranges::any_of(graph.links(), [&](const auto& l) {
            return l.src.element == box && l.sink.element == b.id;
          });
      if (!led_to && !meets(box, b.id)) continue;
      out.insert(b.id);
      next.push_back(b.id);
    }
  }
  return out;
}

bool AllAt(const Places& kept, const Places& places) {
  return std::ranges::all_of(places, [&kept](const auto& place) {
    const auto it = kept.find(place.first);
    return it != kept.end() && it->second.x == place.second.x &&
           it->second.y == place.second.y;
  });
}

}  // namespace

Places Arrangement::Place(const model::Graph& graph,
                          const std::map<std::string, BoxSize>& sizes,
                          double width) {
  if (ByHand() && next_) {
    for (const DiagramBox& b : BoxesOf(graph, {})) {
      if (kept_.contains(b.id)) continue;
      const BoxSize size = SizeOf(sizes, b.id);
      kept_[b.id] = {next_->x - size.width / 2, next_->y - size.height / 2};
      next_.reset();
      break;
    }
  }
  if (ByHand()) {
    KeepRooms(graph);
    MakeRooms(graph, sizes);
  }
  shown_ = Placement(graph, sizes, kept_, width);
  if (ByHand()) kept_.insert(shown_.begin(), shown_.end());
  return shown_;
}

void Arrangement::KeepRooms(const model::Graph& graph) {
  auto turn = [&](Room& room) {
    const bool there = std::ranges::any_of(
        room.put_in,
        [&graph](const std::string& id) { return graph.Find(id) != nullptr; });
    if (there == room.open) return;
    room.open = there;
    // Only when the user has moved none of them since.
    if (!AllAt(kept_, there ? room.before : room.after)) return;
    for (const auto& [id, at] : there ? room.after : room.before) {
      kept_[id] = at;
    }
  };
  // The last that was made closes first.
  // NOLINTNEXTLINE(modernize-loop-convert): clang-uml cannot read std::views.
  for (auto room = rooms_.rbegin(); room != rooms_.rend(); ++room) {
    if (room->open) turn(*room);
  }
  for (Room& room : rooms_) {
    if (!room.open) turn(room);
  }
}

void Arrangement::MakeRooms(const model::Graph& graph,
                            const std::map<std::string, BoxSize>& sizes) {
  for (const auto& link : graph.links()) {
    const std::string& behind = link.sink.element;
    if (!kept_.contains(behind)) continue;
    // Back over the new ones, to the one they were put behind.
    std::vector<std::string> put_in;
    double wide = layoutengine::kBetweenLayers;
    std::string box = link.src.element;
    while (!box.empty() && !kept_.contains(box) &&
           std::ranges::find(put_in, box) == put_in.end()) {
      put_in.push_back(box);
      wide += SizeOf(sizes, box).width + layoutengine::kBetweenLayers;
      const auto into = std::ranges::find_if(
          graph.links(),
          [&box](const auto& l) { return l.sink.element == box; });
      box = into == graph.links().end() ? "" : into->src.element;
    }
    if (put_in.empty() || box.empty() || !kept_.contains(box)) continue;
    const double end = kept_.at(box).x + SizeOf(sizes, box).width;
    const double dx = end + wide - kept_.at(behind).x;
    // One that is not to the right of it has a row of its own.
    if (dx <= 0 || kept_.at(behind).x < end) continue;
    Room room{std::move(put_in), {}, {}};
    for (const std::string& id : Following(behind, dx, graph, sizes, kept_)) {
      room.before[id] = kept_.at(id);
      kept_.at(id).x += dx;
      room.after[id] = kept_.at(id);
    }
    rooms_.push_back(std::move(room));
  }
}

void Arrangement::Move(std::int64_t at, const std::set<std::string>& boxes,
                       double dx, double dy) {
  Places after = kept_;
  after.insert(shown_.begin(), shown_.end());
  for (const std::string& box : boxes) {
    const auto it = after.find(box);
    if (it == after.end()) continue;
    it->second.x += dx;
    it->second.y += dy;
  }
  Add(at, std::move(after));
}

void Arrangement::LayOut(std::int64_t at) {
  if (ByHand()) Add(at, {});
}

void Arrangement::Add(std::int64_t at, Places after) {
  Edited();
  steps_.push_back({at, kept_, after});
  done_ = steps_.size();
  kept_ = std::move(after);
}

bool Arrangement::CanUndo(std::int64_t at) const {
  return done_ > 0 && steps_[done_ - 1].at == at;
}

bool Arrangement::CanRedo(std::int64_t at) const {
  return done_ < steps_.size() && steps_[done_].at == at;
}

void Arrangement::Undo() {
  if (done_ == 0) return;
  kept_ = steps_[--done_].before;
}

void Arrangement::Redo() {
  if (done_ == steps_.size()) return;
  kept_ = steps_[done_++].after;
}

void Arrangement::Edited() {
  steps_.erase(steps_.begin() + static_cast<std::ptrdiff_t>(done_),
               steps_.end());
}

void Arrangement::Clear() { *this = Arrangement(); }

}  // namespace gps::doc
