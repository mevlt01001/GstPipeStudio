// menus.h – the window's menus.
// Secret: what is in which menu and in which order (a table), and how a
// command becomes an action: its words, its keys, whether it is on, why not.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_MENUS_MENUS_H_
#define GPS_UI_MENUS_MENUS_H_

#include <map>
#include <string>
#include <vector>

#include <QObject>
#include <QString>

#include "commands/commands.h"
#include "qtui/theme.h"

class QAction;
class QMenu;
class QMenuBar;
class QWidget;

namespace gps::ui {

class Menus : public QObject {
  Q_OBJECT

 public:
  explicit Menus(QWidget* window);  // whose keys they are

  QMenuBar* bar() const { return bar_; }
  QAction* action(commands::Command command) const;
  // By its title, "Help"; nullptr: there is none.
  QMenu* Named(const QString& title) const;
  // Which commands are on now, and what each says.
  void Refresh(const commands::State& state);

  // File > Open Recent, the last one first.
  void ShowRecent(const std::vector<std::string>& paths);
  // View > Theme, and Let AI Clients Work Here: what is chosen. No signal.
  void ShowScheme(qtui::Scheme scheme);
  qtui::Scheme ShownScheme() const;
  QAction* SchemeAction(qtui::Scheme scheme) const;
  QAction* AiAction() const { return ai_; }

 signals:
  void Wanted(gps::commands::Command command);
  void OpenWanted(const std::string& path);
  void SchemeWanted(gps::qtui::Scheme scheme);
  void AiWanted(bool on);

 private:
  QMenuBar* bar_;
  QMenu* recent_;
  QMenu* theme_;
  QAction* ai_;
  std::map<commands::Command, QAction*> actions_;
  std::map<qtui::Scheme, QAction*> schemes_;
};

}  // namespace gps::ui

#endif  // GPS_UI_MENUS_MENUS_H_
