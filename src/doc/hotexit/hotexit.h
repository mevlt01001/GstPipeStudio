// hotexit.h – one document's part in hot exit: when its unsaved work is written
// to the backups, and when its backup goes.
// Secret: the wait after a change; that work not saved is written and a
// document that is what its file holds has no backup; that the backup it was
// reopened from is the one it goes on writing. The caller gives the time and
// calls Write when it is due (and when the program quits). Of the backups'
// files it knows nothing (doc.backups).
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_HOTEXIT_HOTEXIT_H_
#define GPS_DOC_HOTEXIT_HOTEXIT_H_

#include <chrono>
#include <optional>
#include <string>

#include "doc/backups/backups.h"
#include "doc/session/session.h"
#include "os/clock/clock.h"

namespace gps::doc {

class HotExit {
 public:
  static constexpr std::chrono::milliseconds kWait{1000};

  explicit HotExit(Backups& backups) : backups_(backups) {}

  void Changed(os::Moment now);  // the document did: Write is due after kWait
  // When to call Write, if it is due; 0: now.
  std::optional<std::chrono::milliseconds> DueIn(os::Moment now) const;
  // Now: the work not saved written, or the backup gone when there is none;
  // nothing is due after it. Why it could not be written, or nullopt.
  // held: the document was not checked yet (Backup's).
  std::optional<std::string> Write(const Session& session, bool held = false);
  void Drop();  // the document goes, its work saved or let go: so does this
  void ContinueFrom(const std::string& id);  // reopened from that backup

 private:
  Backups& backups_;
  std::string id_;  // "": nothing written
  std::optional<os::Moment> due_;
};

}  // namespace gps::doc

#endif  // GPS_DOC_HOTEXIT_HOTEXIT_H_
