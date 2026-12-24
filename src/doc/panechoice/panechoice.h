// panechoice.h – which pane below the work is open.
// Secret: what opens and closes by itself (what was asked for shows its
// answer), and that it gives way again to what the user had chosen.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_PANECHOICE_PANECHOICE_H_
#define GPS_DOC_PANECHOICE_PANECHOICE_H_

namespace gps::doc {

// kLive: a pipeline's numbers, or what an element of one's own did when it was
// tried. kLog: what a run, or a build, wrote.
enum class Pane { kNone, kProblems, kLive, kLog };

class PaneChoice {
 public:
  Pane Open() const { return itself_ == Pane::kNone ? user_ : itself_; }

  void Press(Pane pane);  // the user, on its name: the open one closes
  void Toggle();          // closes the open one, or opens the last one again

  // A check has an answer. asked: by the user, not after an edit.
  void Checked(bool asked, bool problems);
  void RunBegan();
  void Edited();      // the numbers are of another pipeline
  void BuildBegan();  // an element of one's own is made into a plugin
  void Tried();       // and was played on a test picture

 private:
  void Itself(Pane pane);
  void Done(Pane pane);  // what it opened for is over

  Pane user_ = Pane::kNone;
  Pane itself_ = Pane::kNone;  // over the user's
  Pane last_ = Pane::kProblems;
};

}  // namespace gps::doc

#endif  // GPS_DOC_PANECHOICE_PANECHOICE_H_
