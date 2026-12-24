// help.h – what the Help menu opens.
// Secret: the web pages' addresses, and how each answer is shown: a window of
// its own over the main one. Nothing is sent, and no page is opened, but by
// the button that says so.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_HELP_HELP_H_
#define GPS_UI_HELP_HELP_H_

#include <functional>
#include <string>
#include <vector>

#include <QObject>
#include <QWidget>

#include "commands/commands.h"
#include "doc/environment/environment.h"
#include "doc/support/support.h"

class QMenuBar;

namespace gps::ui {

class Help : public QObject {
  Q_OBJECT

 public:
  // What a program knows and the window does not.
  struct From {
    std::string examples, licenses;  // folders
    // This computer and this program, for a report and About.
    std::function<doc::SupportInfo()> computer = [] {
      return doc::SupportInfo{};
    };
    // Opens a page in the browser; none: the desktop does.
    std::function<void(const std::string& url)> browser = {};
  };
  // Asked when a window that shows it opens.
  struct Asks {
    // What the pipeline in front went through, added to what is known of the
    // computer.
    std::function<void(doc::SupportInfo& info)> pipeline;
    std::function<std::vector<doc::Lack>()> lacking;
    std::function<std::string()> gstreamer;  // that it is ready, or why not
  };
  // menus: the keys shown are theirs.
  Help(From from, Asks asks, const QMenuBar& menus, QWidget* window);

  // One of its commands, kGuide to kAbout. Returns at once.
  void Do(commands::Command command);

 signals:
  // The pipeline that comes with the studio: to be opened as a new one.
  void ExampleWanted(const std::string& path);

 private:
  void Browse(const std::string& url) const;
  void Examples();
  void Shortcuts();
  void Missing();
  void Report();
  void Licenses();
  void About();

  From from_;
  Asks asks_;
  const QMenuBar& menus_;
  QWidget* window_;
};

}  // namespace gps::ui

#endif  // GPS_UI_HELP_HELP_H_
