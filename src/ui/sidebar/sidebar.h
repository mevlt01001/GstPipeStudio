// sidebar.h – the rail and the panel it shows: one at a time, or none.
// Secret (C37, the frame): how the panels take turns: a click on another's
// button shows it, a click on the shown one's hides it.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_SIDEBAR_SIDEBAR_H_
#define GPS_V3_UI_SIDEBAR_SIDEBAR_H_

#include <vector>

#include <QObject>
#include <QString>
#include <QWidget>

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
  // glyph: the button's; title: over the panel. The first added is shown.
  void Add(const QString& glyph, const QString& title, const QString& tip,
           QWidget* panel);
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

#endif  // GPS_V3_UI_SIDEBAR_SIDEBAR_H_
