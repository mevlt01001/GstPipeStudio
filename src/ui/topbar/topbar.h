// topbar.h – the bar over the window: the menus, the search, what the
// pipeline is now, Validate, Stop and Run, and the window's own buttons.
// Secret (C37, the frame): what the bar says for a state (a word and its
// colour), how its buttons follow their commands, and what it leaves out
// when the window is narrow. It is the window's title bar: dragged, it moves
// the window; double-clicked, it maximizes it.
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
class QMouseEvent;
class QResizeEvent;
class QToolButton;

namespace gps::ui {

class TopBar : public QWidget {
  Q_OBJECT

 public:
  // The buttons show the actions: their text, whether they are on, why not.
  // search: what the field in the middle opens (the command palette).
  struct Actions {
    QAction *undo, *redo, *search, *validate, *stop, *run;
  };
  TopBar(QMenuBar* menus, const Actions& actions, QWidget* parent = nullptr);
  TopBar(const TopBar&) = delete;
  TopBar& operator=(const TopBar&) = delete;
  ~TopBar() override;

  // Running, validating, the last verdict; elements: how many the document
  // has.
  void ShowState(const commands::State& state, int elements);
  QString Word() const;  // what it says now; "" says nothing

 protected:
  void changeEvent(QEvent* event) override;           // the colours: again
  void mousePressEvent(QMouseEvent* event) override;  // moves
  void mouseDoubleClickEvent(QMouseEvent* event) override;  // maximizes
  void resizeEvent(QResizeEvent* event) override;           // what fits
  bool eventFilter(QObject* watched, QEvent* event) override;

 private:
  enum class Tone { kMuted, kLive, kWarning, kError };
  void Color();

  void Fit();  // narrow: the brand, the word and the search's text go first

  QLabel* brand_;
  QLabel* word_;
  QToolButton* search_;
  QToolButton* maximize_;
  QString search_text_;
  Tone tone_ = Tone::kMuted;
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_TOPBAR_TOPBAR_H_
