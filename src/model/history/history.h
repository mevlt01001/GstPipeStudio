// history.h – the undo history of a document.
// Secret (C42): a step is the whole document as it was (documents are small:
// a copy is cheap and never wrong), and how many steps are kept.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_MODEL_HISTORY_HISTORY_H_
#define GPS_V3_MODEL_HISTORY_HISTORY_H_

#include <cstddef>
#include <cstdint>
#include <deque>

#include "model/graph/graph.h"

namespace gps::model {

class History {
 public:
  static constexpr int kMaxUndos =
      64;  // v2: pipeline/pipeline/pipeline.cpp:186

  explicit History(Graph first);
  // Forgets every step; first is the only one, with a number not given yet.
  void Reset(Graph first);

  const Graph& now() const { return states_[index_].graph; }  // shown now
  std::int64_t at() const { return states_[index_].at; }      // never reused

  // Forgets what could be redone; the oldest step goes past kMaxUndos.
  void Add(Graph next);
  bool CanUndo() const { return index_ > 0; }
  bool CanRedo() const { return index_ + 1 < states_.size(); }
  void Undo();  // nothing when it cannot
  void Redo();

 private:
  struct State {
    Graph graph;
    std::int64_t at;
  };
  std::deque<State> states_;
  std::size_t index_ = 0;
  std::int64_t last_at_ = 0;
};

}  // namespace gps::model

#endif  // GPS_V3_MODEL_HISTORY_HISTORY_H_
