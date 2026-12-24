// sidebar.h – the rail and the panel it shows: one at a time, or none.
// Secret: how the panels take turns (a click on another's button shows it, a
// click on the shown one's hides it), and that what is no panel, as the
// settings, stands at the rail's foot.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_SIDEBAR_SIDEBAR_H_
#define GPS_UI_SIDEBAR_SIDEBAR_H_

#include <vector>

#include <QObject>
#include <QString>
#include <QWidget>

#include "qtui/icons.h"

class QLabel;
class QStackedWidget;
class QToolButton;
class QVBoxLayout;

namespace gps::ui {

class SideBar : public QWidget {  // the panel; its place is the window's
  Q_OBJECT

 public:
  explicit SideBar(QWidget* parent = nullptr);
  SideBar(const SideBar&) = delete;
  SideBar& operator=(const SideBar&) = delete;
  ~SideBar() override;

  QWidget* rail() const { return rail_; }  // the buttons, beside the panel
  // title: over the panel. The first added is shown. A panel goes from side to
  // side: its margins are its own.
  void Add(qtui::Icon icon, const QString& title, const QString& tip,
           QWidget* panel);
  // At the foot, the first added on top: a press on it is the caller's.
  QToolButton* AddBelow(qtui::Icon icon, const QString& tip);
  void Show(const QWidget* panel);
  bool Shows(const QWidget* panel) const;
  // No panel has a say now (a tab that needs none): they are not shown, the
  // buttons are off; the choice stays.
  void SetOff(bool off);

 signals:
  void Changed();  // another panel, or none

 private:
  struct Page {
    QToolButton* button;
    QWidget* panel;
    QString title;
  };
  QToolButton* Button(qtui::Icon icon, const QString& tip);
  void Choose(int index);  // -1: none

  QWidget* rail_;
  QVBoxLayout* buttons_;
  QLabel* title_;
  QStackedWidget* panels_;
  std::vector<Page> pages_;
  int shown_ = -1;
  bool off_ = false;
};

}  // namespace gps::ui

#endif  // GPS_UI_SIDEBAR_SIDEBAR_H_
