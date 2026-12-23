// arrangement.cc – see arrangement.h.
// SPDX-License-Identifier: MIT
#include "doc/arrangement/arrangement.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>

#include "doc/diagram/diagram.h"
#include "layoutengine/layoutengine.h"
#include "model/graph/graph.h"

namespace gps::doc {

Places Arrangement::Place(const model::Graph& graph,
                          const std::map<std::string, BoxSize>& sizes) {
  if (ByHand() && next_) {
    for (const DiagramBox& b : BoxesOf(graph, {})) {
      if (kept_.contains(b.id)) continue;
      const auto it = sizes.find(b.id);
      const BoxSize size = it == sizes.end() ? kUnmeasured : it->second;
      kept_[b.id] = {next_->x - size.width / 2, next_->y - size.height / 2};
      next_.reset();
      break;
    }
  }
  shown_ = Placement(graph, sizes, kept_);
  if (ByHand()) kept_.insert(shown_.begin(), shown_.end());
  return shown_;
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
