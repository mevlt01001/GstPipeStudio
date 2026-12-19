// topbar.h – the bar over the window: the menus, the search, what the
// pipeline is now, and Validate, Stop and Run.
// Secret (C37, the frame): what the bar says for a state (a word and its
// colour) and how its buttons follow their commands.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_TOPBAR_TOPBAR_H_
#define GPS_V3_UI_TOPBAR_TOPBAR_H_

#include <QObject>
#include <QString>
#include <QWidget>

#include "commands/commands.h"

class QAction;
class QEvent;
class QLabel;
class QMenuBar;

namespace gps::ui {

class TopBar : public QWidget {
  Q_OBJECT

 public:
  // The buttons show the actions: their text, whether they are on, why not.
  // search: what the field in the middle opens (the command palette).
  TopBar(QMenuBar* menus, QAction* search, QAction* validate, QAction* stop,
         QAction* run, QWidget* parent = nullptr);
  TopBar(const TopBar&) = delete;
  TopBar& operator=(const TopBar&) = delete;
  ~TopBar() override;

  // Running, validating, the last verdict; elements: how many the document
  // has.
  void ShowState(const commands::State& state, int elements);
  QString Word() const;  // what it says now; "" says nothing

 protected:
  void changeEvent(QEvent* event) override;  // the colours: again

 private:
  enum class Tone { kMuted, kLive, kWarning, kError };
  void Color();

  QLabel* word_;
  Tone tone_ = Tone::kMuted;
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_TOPBAR_TOPBAR_H_
