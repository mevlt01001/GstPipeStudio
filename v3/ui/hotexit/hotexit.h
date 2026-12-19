// hotexit.h – one document's part in hot exit: when its unsaved work is
// written to the backups and when its backup goes.
// Secret (C25, hot exit): a second after a change the work not saved is
// written, its backup goes once the document is what its file holds (saved,
// undone to it); quitting writes what waits, closing the tab drops it. Of the
// backups' files it knows nothing (doc.backups).
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_HOTEXIT_HOTEXIT_H_
#define GPS_V3_UI_HOTEXIT_HOTEXIT_H_

#include <functional>
#include <string>

#include <QTimer>

#include "doc/backups/backups.h"
#include "doc/session/session.h"

namespace gps::ui {

class HotExit {
 public:
  static constexpr int kDelayMs = 1000;

  // say: why a backup could not be written.
  HotExit(doc::Backups& backups, const doc::Session& session,
          std::function<void(const std::string&)> say);
  HotExit(const HotExit&) = delete;
  HotExit& operator=(const HotExit&) = delete;
  ~HotExit() = default;  // its backup stays: the window may have quit

  void Changed();  // the document did: written or dropped a little later
  void Flush();    // now: the window quits
  void Drop();     // the tab closes, its work saved or let go
  void ContinueFrom(const std::string& id);  // reopened from that backup

 private:
  doc::Backups& backups_;
  const doc::Session& session_;
  std::function<void(const std::string&)> say_;
  std::string id_;  // "": nothing written
  QTimer timer_;
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_HOTEXIT_HOTEXIT_H_
