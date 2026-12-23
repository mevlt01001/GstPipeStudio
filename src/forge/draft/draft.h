// draft.h – what was written in an element and is not in its file yet.
// Secret (C65): when a text may go into the file, which other programs write
// too: only while the hole it is for still has the text this author last saw
// there. Otherwise, and when the workshop refuses it, the text is kept here,
// with why, until it is written again, or the author chooses.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_FORGE_DRAFT_DRAFT_H_
#define GPS_V3_FORGE_DRAFT_DRAFT_H_

#include <map>
#include <string>
#include <utility>

#include "forge/workshop/workshop.h"

namespace gps::forge {

class Draft {
 public:
  struct Held {
    std::string text;
    bool script = false;  // the work's script; otherwise a hole's C++
    std::string why;      // it is not in the file; "": not tried yet
    bool theirs = false;  // another program changed that hole meanwhile
  };

  Draft(Workshop& workshop, std::string id)
      : workshop_(workshop), id_(std::move(id)) {
    Know();
  }

  void Hold(const std::string& hole, const std::string& text);
  void HoldScript(const std::string& script);  // for the hole `work`
  // What is held, into the file, each as it can; true when it was changed.
  bool Write();

  const std::map<std::string, Held>& held() const { return held_; }
  bool stuck() const;  // something could not be written

  // True when the file is not what was last known here.
  bool Changed() const;
  // The file as it is now is known; a held text whose hole changed there is
  // `theirs` from now on, until one of the two is chosen.
  void Know();
  void KeepMine(const std::string& hole);  // written over theirs by Write()
  void TakeTheirs(const std::string& hole);

  // Why the file cannot be read in parts though it has some (its marker lines
  // were changed: Workshop::Restore puts them right); "" when it can.
  std::string Broken() const;

 private:
  Workshop& workshop_;
  std::string id_;
  std::map<std::string, Held> held_;  // by hole
  std::string seen_;                  // the file, as last known
  std::string base_;                  // the same, as last read in parts
};

}  // namespace gps::forge

#endif  // GPS_V3_FORGE_DRAFT_DRAFT_H_
