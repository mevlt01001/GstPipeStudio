// validationschedule.h – when a document is validated again.
// Secret: the wait after an edit, longer when a validation takes long, that an
// edit cancels the validation that runs, and that one of a document from
// somewhere else waits until it is asked for. The caller gives the time and
// starts the validation.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_VALIDATIONSCHEDULE_VALIDATIONSCHEDULE_H_
#define GPS_DOC_VALIDATIONSCHEDULE_VALIDATIONSCHEDULE_H_

#include <chrono>
#include <optional>

#include "os/clock/clock.h"

namespace gps::doc {

class ValidationSchedule {
 public:
  static constexpr std::chrono::milliseconds kWait{35};
  static constexpr std::chrono::milliseconds kLongestWait{1500};

  // These three cancel the one that runs (cancel_wanted); its Finished comes
  // later.
  void Edited(os::Moment now);  // the document changed: one is due after Wait()
  void DueNow();                // open, import: one is due at once
  void Cancel();                // the status bar's Cancel: none is due
  void Asked();                 // Check: one is due at once, held or not

  // Whether the document that is here now waits for Asked: none is due before.
  void Hold(bool held);
  bool held() const { return held_; }

  // When to start one, if one is due and none runs; 0: now.
  std::optional<std::chrono::milliseconds> DueIn(os::Moment now) const;
  int Started();          // the id of the run; nothing is due
  void Finished(int id);  // a late Finished of an earlier run changes nothing
  // How long the last one played: after seconds of loading a model, one waits
  // for the next change of several, and does not load it for each.
  void Took(double ms);
  std::chrono::milliseconds Wait() const { return wait_; }

  bool running() const { return running_ != 0; }
  bool cancel_wanted() const { return cancel_wanted_; }  // until it finishes

 private:
  void CancelRunning();

  std::optional<os::Moment> due_;
  std::chrono::milliseconds wait_ = kWait;
  int running_ = 0;  // its id; 0: none
  int last_id_ = 0;
  bool cancel_wanted_ = false;
  bool held_ = false;
};

}  // namespace gps::doc

#endif  // GPS_DOC_VALIDATIONSCHEDULE_VALIDATIONSCHEDULE_H_
