// dock.h – the work, and below it a strip of one line that opens panes.
// Secret: how the strip tells (a name with its count, one sentence, a guest),
// what gives way when it is narrow, and that the panes have one height in
// every tab, kept while the program runs. Which pane is open is not its to
// say: a press is told, and Open() opens.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_DOCK_DOCK_H_
#define GPS_UI_DOCK_DOCK_H_

#include <map>

#include <QObject>
#include <QString>
#include <QTimer>
#include <QWidget>

#include "doc/panechoice/panechoice.h"
#include "doc/standing/standing.h"

class QHBoxLayout;
class QResizeEvent;
class QShowEvent;
class QSplitter;
class QStackedWidget;
class QToolButton;

namespace gps::ui {

class Dock : public QWidget {
  Q_OBJECT

 public:
  explicit Dock(QWidget* work, QWidget* parent = nullptr);
  Dock(const Dock&) = delete;
  Dock& operator=(const Dock&) = delete;
  ~Dock() override;

  void Add(doc::Pane pane, const QString& name, const QString& tip,
           QWidget* content);
  void Open(doc::Pane pane);                 // kNone: only the strip
  bool Shows(const QWidget* content) const;  // its pane is open
  void SetCount(doc::Pane pane, int count);  // of errors, beside the name

  void ShowStanding(const doc::Standing& standing);
  // In the sentence's place, for a while.
  void Say(const QString& text, int ms = 6000);
  QString Sentence() const;  // what is shown there now
  // Who else works on it ("claude-code"), and what it did last; "": nobody.
  void ShowGuest(const QString& who, const QString& last);
  QString Guest() const;

 signals:
  void Pressed(gps::doc::Pane pane);
  void Toggled();  // the arrow at the end: open or close
  void CancelWanted();

 protected:
  void showEvent(QShowEvent* event) override;
  void resizeEvent(QResizeEvent* event) override;

 private:
  class Name;  // a pane's, on the strip
  class Line;  // the sentence

  void Size();  // the panes' height, as in every other tab
  void Tell();

  QSplitter* split_;
  QStackedWidget* panes_;
  QWidget* strip_;
  QHBoxLayout* names_;
  std::map<doc::Pane, Name*> name_;
  std::map<doc::Pane, QWidget*> content_;
  Line* line_;
  Line* guest_;
  QToolButton* cancel_;
  QToolButton* arrow_;
  doc::Standing standing_;
  QString said_;
  QTimer said_timer_;
};

}  // namespace gps::ui

#endif  // GPS_UI_DOCK_DOCK_H_
