// arrangement.h – where the user put the boxes, while the document is open.
// Secret: how long a place given by hand is kept. A move is no change of the
// document: a file says what plays, not how it was looked at. So no place is
// saved, and the next opening lays everything out anew. Until a box is moved
// the layout places all of them; from then on only new ones are placed, and
// the others stay, but for this: what a new one is put in front of steps aside
// when there is no room, and back when that one is gone. A move is undone among
// the document's own steps, in the order they were made.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_ARRANGEMENT_ARRANGEMENT_H_
#define GPS_DOC_ARRANGEMENT_ARRANGEMENT_H_

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "doc/diagram/diagram.h"
#include "layoutengine/layoutengine.h"
#include "model/graph/graph.h"

namespace gps::doc {

using Places = std::map<std::string, layoutengine::Placed>;

class Arrangement {
 public:
  // Every box of the document, placed. sizes, width: as doc::Placement's.
  Places Place(const model::Graph& graph,
               const std::map<std::string, BoxSize>& sizes, double width = 0);
  bool ByHand() const { return !kept_.empty(); }

  // at: the document's state it is done in (Session::at).
  void Move(std::int64_t at, const std::set<std::string>& boxes, double dx,
            double dy);
  void LayOut(std::int64_t at);  // the layout places all of them again
  // The next new box has its middle there, when boxes were moved by hand; the
  // layout has its own place for it otherwise. nullopt: no more.
  void PutNext(std::optional<layoutengine::Placed> middle) { next_ = middle; }

  // Whether a move, not the document's step, is the last that was done (or
  // undone) in this state.
  bool CanUndo(std::int64_t at) const;
  bool CanRedo(std::int64_t at) const;
  void Undo();  // nothing when there is none
  void Redo();
  void Edited();  // the document changed: what was undone cannot be redone
  void Clear();   // another document

 private:
  struct Step {
    std::int64_t at;
    Places before, after;
  };
  // What stepped aside for boxes put between two others.
  struct Room {
    std::vector<std::string> put_in;
    Places before, after;
    bool open = true;
  };
  void Add(std::int64_t at, Places after);
  void KeepRooms(const model::Graph& graph);  // as the boxes come and go
  void MakeRooms(const model::Graph& graph,
                 const std::map<std::string, BoxSize>& sizes);

  Places kept_;   // empty: the layout places them; a box that is gone keeps
                  // its place, for an undo to bring it back to
  Places shown_;  // what Place last said
  std::optional<layoutengine::Placed> next_;
  std::vector<Room> rooms_;
  std::vector<Step> steps_;
  std::size_t done_ = 0;  // how many of steps_; the others were undone
};

}  // namespace gps::doc

#endif  // GPS_DOC_ARRANGEMENT_ARRANGEMENT_H_
