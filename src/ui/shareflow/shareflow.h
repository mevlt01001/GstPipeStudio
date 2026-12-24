// shareflow.h – the open document given to others, from the window.
// Secret: what of it goes into a picture's file or onto the clipboard, and what
// the user is told: what was left out because it is private.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_SHAREFLOW_SHAREFLOW_H_
#define GPS_UI_SHAREFLOW_SHAREFLOW_H_

#include <functional>
#include <string>
#include <utility>

#include <QImage>

#include "commands/commands.h"
#include "doc/session/session.h"
#include "qtui/prompt.h"

namespace gps::ui {

class ShareFlow {
 public:
  struct Hooks {
    std::function<QImage()> drawn;      // the canvas, all of it
    std::function<std::string()> name;  // the document's
    std::function<void(const std::string&)> say;
  };
  // home: the user's own folder, which is private.
  ShareFlow(const doc::Session& session, qtui::Prompt& prompt, std::string home,
            Hooks hooks)
      : session_(session),
        prompt_(prompt),
        home_(std::move(home)),
        hooks_(std::move(hooks)) {}
  ShareFlow(const ShareFlow&) = delete;
  ShareFlow& operator=(const ShareFlow&) = delete;
  ~ShareFlow() = default;

  // kSavePicture, kCopyLaunch or kCopyLink; false: another one.
  bool Do(commands::Command command);

 private:
  void SavePicture();
  void CopyLaunch();
  void CopyLink();

  const doc::Session& session_;
  qtui::Prompt& prompt_;
  std::string home_;
  Hooks hooks_;
};

}  // namespace gps::ui

#endif  // GPS_UI_SHAREFLOW_SHAREFLOW_H_
