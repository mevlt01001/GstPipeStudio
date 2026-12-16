// history.cc – see history.h.
// SPDX-License-Identifier: MIT
#include "model/history/history.h"

#include <utility>

#include "model/graph/graph.h"

namespace gps::model {

History::History(Graph first) {
  states_.push_back({std::move(first), last_at_});
}

void History::Reset(Graph first) {
  states_.clear();
  states_.push_back({std::move(first), ++last_at_});
  index_ = 0;
}

void History::Add(Graph next) {
  states_.resize(index_ + 1);
  states_.push_back({std::move(next), ++last_at_});
  if (states_.size() > kMaxUndos + 1) states_.pop_front();
  index_ = states_.size() - 1;
}

void History::Undo() {
  if (CanUndo()) --index_;
}

void History::Redo() {
  if (CanRedo()) ++index_;
}

}  // namespace gps::model
