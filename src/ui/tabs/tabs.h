// tabs.h – what is open, a tab each.
// Secret: how a tab is closed and how one is added (the + stands behind the
// last of them), and how one that is not saved looks.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_TABS_TABS_H_
#define GPS_UI_TABS_TABS_H_

#include <vector>

#include <QObject>
#include <QString>
#include <QTabWidget>

class QEvent;
class QResizeEvent;
class QToolButton;
class QWidget;

namespace gps::ui {

class Tabs : public QTabWidget {
  Q_OBJECT

 public:
  explicit Tabs(QWidget* parent = nullptr);

  void Add(QWidget* page, const QString& name);  // made the one in front
  // changed: it has what is not saved yet.
  void Tell(QWidget* page, const QString& name, bool changed,
            const QString& tip);
  void Step(int by);  // to the next one, round the end

  // Those of a kind, from left to right.
  template <typename Page>
  std::vector<Page*> All() const {
    std::vector<Page*> all;
    for (int i = 0; i < count(); ++i) {
      if (auto* page = qobject_cast<Page*>(widget(i))) all.push_back(page);
    }
    return all;
  }

 signals:
  void NewWanted();

 protected:
  void resizeEvent(QResizeEvent* event) override;
  void tabInserted(int index) override;
  void tabRemoved(int index) override;
  bool eventFilter(QObject* watched, QEvent* event) override;

 private:
  void Place();  // the +

  QToolButton* more_;
};

}  // namespace gps::ui

#endif  // GPS_UI_TABS_TABS_H_
