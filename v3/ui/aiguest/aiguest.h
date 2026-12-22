// aiguest.h – lets AI clients work on the document in front.
// Secret (C69): what they may do to it and when: nothing while it runs, while
// the user answers a question, or on a state they have not seen; each change
// is one step the user can undo, and is told.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_AIGUEST_AIGUEST_H_
#define GPS_V3_UI_AIGUEST_AIGUEST_H_

#include <functional>
#include <memory>
#include <optional>
#include <string>

#include <QObject>
#include <QSocketNotifier>

#include "ai/bridge/bridge.h"

namespace gps::ui {

class Document;

class AiGuest : public QObject {
  Q_OBJECT

 public:
  struct Window {  // what is asked of it
    std::function<Document&()> front;
    std::function<void(const std::string& path)> open;  // in front then
    std::function<void()> reread;  // the elements and templates, everywhere
  };
  // socket: os::Places::window.
  AiGuest(std::string socket, Window window);
  AiGuest(const AiGuest&) = delete;
  AiGuest& operator=(const AiGuest&) = delete;
  ~AiGuest() override;

  std::optional<std::string> Start();  // why not: no client can come then
  void Stop();

 signals:
  // what: "added queue_3"; "": it only looked.
  void Did(const std::string& who, const std::string& what);

 private:
  ai::Answered Answer(const ai::Ask& ask);
  ai::Answered Put(const ai::Ask& ask);
  ai::Answered Save(const ai::Ask& ask);
  ai::Front Shown() const;

  Window window_;
  ai::Host host_;
  std::unique_ptr<QSocketNotifier> notifier_;
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_AIGUEST_AIGUEST_H_
