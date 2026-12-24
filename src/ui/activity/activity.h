// activity.h – what AI clients did on this computer, listed, the newest first.
// Secret: how something done is shown (in the client's words, its time as
// people say it, who did it), and how the list keeps up while it is seen.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_ACTIVITY_ACTIVITY_H_
#define GPS_UI_ACTIVITY_ACTIVITY_H_

#include <functional>
#include <vector>

#include <QObject>
#include <QTimer>
#include <QWidget>

#include "ai/audit/audit.h"

class QHideEvent;
class QLabel;
class QListWidget;
class QShowEvent;

namespace gps::ui {

class ActivityPane : public QWidget {
  Q_OBJECT

 public:
  // read: the last things done, the newest first.
  explicit ActivityPane(std::function<std::vector<ai::Done>()> read,
                        QWidget* parent = nullptr);
  ActivityPane(const ActivityPane&) = delete;
  ActivityPane& operator=(const ActivityPane&) = delete;
  ~ActivityPane() override;

  void Look();  // read again
  QListWidget& list() const { return *list_; }

 protected:
  void showEvent(QShowEvent* event) override;
  void hideEvent(QHideEvent* event) override;

 private:
  std::function<std::vector<ai::Done>()> read_;
  std::vector<ai::Done> shown_;
  bool looked_ = false;
  QLabel* note_;
  QListWidget* list_;
  QTimer again_;
};

}  // namespace gps::ui

#endif  // GPS_UI_ACTIVITY_ACTIVITY_H_
