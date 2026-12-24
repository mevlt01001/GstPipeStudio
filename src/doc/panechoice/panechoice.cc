// panechoice.cc – see panechoice.h.
// SPDX-License-Identifier: MIT
#include "doc/panechoice/panechoice.h"

namespace gps::doc {

void PaneChoice::Press(Pane pane) {
  user_ = Open() == pane ? Pane::kNone : pane;
  itself_ = Pane::kNone;
  last_ = pane;
}

void PaneChoice::Toggle() { Press(Open() == Pane::kNone ? last_ : Open()); }

void PaneChoice::Checked(bool asked, bool problems) {
  if (!problems) {
    Done(Pane::kProblems);
  } else if (asked) {
    Itself(Pane::kProblems);
  }
}

void PaneChoice::RunBegan() {
  if (Open() != Pane::kLog) Itself(Pane::kLive);  // the log is watched
}

void PaneChoice::Edited() { Done(Pane::kLive); }

void PaneChoice::BuildBegan() { Itself(Pane::kLog); }

void PaneChoice::Tried() { Itself(Pane::kLive); }

void PaneChoice::Itself(Pane pane) {
  if (Open() == pane) return;
  itself_ = pane;
  last_ = pane;
}

void PaneChoice::Done(Pane pane) {
  if (itself_ == pane) itself_ = Pane::kNone;
}

}  // namespace gps::doc
