// topbar.h – the bar over the window: the menus, the search, how the pipeline
// is, Check, Run and Stop, and the window's own buttons.
// Secret: how its buttons follow their commands, that Stop stands where Run
// does while something plays, and what the bar leaves out when the window is
// narrow. It is the window's title bar: dragged, it moves the window;
// double-clicked, it maximizes it.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_TOPBAR_TOPBAR_H_
#define GPS_UI_TOPBAR_TOPBAR_H_

#include <QObject>
#include <QString>
#include <QWidget>

#include "doc/standing/standing.h"
#include "qtui/icons.h"

class QAction;
class QEvent;
class QHBoxLayout;
class QMenuBar;
class QMouseEvent;
class QResizeEvent;
class QToolButton;

namespace gps::ui {

class TopBar : public QWidget {
  Q_OBJECT

 public:
  // The buttons are the actions: their words, whether they are on, why not.
  // search: what the field in the middle opens (the command palette).
  struct Actions {
    QAction *undo, *redo, *search, *check, *stop, *run;
  };
  TopBar(QMenuBar* menus, const Actions& actions, QWidget* parent = nullptr);
  TopBar(const TopBar&) = delete;
  TopBar& operator=(const TopBar&) = delete;
  ~TopBar() override;

  void ShowStanding(const doc::Standing& standing, bool running);
  QString Word() const;  // what it says now; "" says nothing

 signals:
  void WordPressed();  // how is it, more exactly?

 protected:
  void changeEvent(QEvent* event) override;                 // its window
  void mousePressEvent(QMouseEvent* event) override;        // moves
  void mouseDoubleClickEvent(QMouseEvent* event) override;  // maximizes
  void resizeEvent(QResizeEvent* event) override;           // what fits
  bool eventFilter(QObject* watched, QEvent* event) override;

 private:
  class Field;

  QToolButton* Button(QAction* action, const char* name);
  QToolButton* Own(qtui::Icon icon, const char* name, const char* tip);
  void Fit();  // narrow: undo and redo go first, then the word

  QHBoxLayout* row_;
  QToolButton* undo_;
  QToolButton* redo_;
  Field* search_;
  QToolButton* word_;
  QToolButton* check_;
  QToolButton* run_;
  QToolButton* stop_;
  QToolButton* maximize_ = nullptr;
};

}  // namespace gps::ui

#endif  // GPS_UI_TOPBAR_TOPBAR_H_
