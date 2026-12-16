// background.h – work done off the GUI thread, its end told back on it.
// Secret (C17, with theme.h): the threads, and how a result crosses back to
// the thread that asked (Qt's queued calls). The GUI never waits for the
// engine: every engine call goes through here.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_QTUI_BACKGROUND_H_
#define GPS_V3_QTUI_BACKGROUND_H_

#include <functional>
#include <memory>
#include <vector>

#include <QObject>
#include <QThread>

namespace gps::qtui {

class Background {
 public:
  Background();
  Background(const Background&) = delete;
  Background& operator=(const Background&) = delete;
  // Waits for the work still running (ask it to end first, by its
  // engine::CancelToken); its done is not called.
  ~Background();

  // work runs on a thread of its own; then done runs on the thread that made
  // this object, in its event loop. A result travels in what both capture.
  void Run(std::function<void()> work, std::function<void()> done);
  int running() const { return static_cast<int>(threads_.size()); }

 private:
  void Ended(QThread* thread);

  std::unique_ptr<QObject> receiver_;  // gone with this: no late done
  std::vector<std::unique_ptr<QThread>> threads_;
};

}  // namespace gps::qtui

#endif  // GPS_V3_QTUI_BACKGROUND_H_
