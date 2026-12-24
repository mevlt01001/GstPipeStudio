// panechoice_test.cc – panes opened by hand and by themselves.
// SPDX-License-Identifier: MIT
#include "doc/panechoice/panechoice.h"

#include <cstdio>

#include "testing/check.h"

using gps::doc::Pane;
using gps::doc::PaneChoice;

int main() {
  std::puts("-- by hand: a press opens, a second one closes");
  PaneChoice c;
  GPS_CHECK(c.Open() == Pane::kNone);
  c.Press(Pane::kLog);
  GPS_CHECK(c.Open() == Pane::kLog);
  c.Press(Pane::kLive);
  GPS_CHECK(c.Open() == Pane::kLive);
  c.Press(Pane::kLive);
  GPS_CHECK(c.Open() == Pane::kNone);
  c.Toggle();
  GPS_CHECK(c.Open() == Pane::kLive);  // the last one again
  c.Toggle();
  GPS_CHECK(c.Open() == Pane::kNone);

  std::puts("-- problems: only for a check that was asked for");
  PaneChoice p;
  p.Checked(false, true);
  GPS_CHECK(p.Open() == Pane::kNone);
  p.Checked(true, true);
  GPS_CHECK(p.Open() == Pane::kProblems);
  p.Checked(false, true);
  GPS_CHECK(p.Open() == Pane::kProblems);
  p.Checked(false, false);  // solved: it closes by itself
  GPS_CHECK(p.Open() == Pane::kNone);
  p.Press(Pane::kProblems);
  p.Checked(false, false);  // opened by hand: it stays
  GPS_CHECK(p.Open() == Pane::kProblems);

  std::puts("-- a run: its numbers, until the pipeline is another");
  PaneChoice r;
  r.RunBegan();
  GPS_CHECK(r.Open() == Pane::kLive);
  r.Checked(false, false);
  GPS_CHECK(r.Open() == Pane::kLive);
  r.Edited();
  GPS_CHECK(r.Open() == Pane::kNone);
  r.Press(Pane::kLog);
  r.RunBegan();  // the log is what the user watches
  GPS_CHECK(r.Open() == Pane::kLog);
  r.Press(Pane::kProblems);
  r.RunBegan();
  GPS_CHECK(r.Open() == Pane::kLive);
  r.Edited();  // back to what was chosen
  GPS_CHECK(r.Open() == Pane::kProblems);

  std::puts("-- an element of one's own: built, then tried");
  PaneChoice e;
  e.BuildBegan();
  GPS_CHECK(e.Open() == Pane::kLog);
  e.Tried();
  GPS_CHECK(e.Open() == Pane::kLive);
  e.Press(Pane::kLive);
  GPS_CHECK(e.Open() == Pane::kNone);
  return gps::testing::Finish("panechoice_test");
}
