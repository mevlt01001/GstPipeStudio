// history.h – a document's earlier versions, listed, to go back to one.
// Secret (C37, the drawer): how a version is shown (its time as people say it,
// and what the save after it did), and how one is chosen.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_HISTORY_HISTORY_H_
#define GPS_V3_UI_HISTORY_HISTORY_H_

#include <string>

#include <QDateTime>
#include <QObject>
#include <QString>
#include <QWidget>

class QEvent;
class QLabel;
class QListWidget;
class QPushButton;

namespace gps::ui {

// "Today 15:04", "Yesterday 09:12", "19 Dec 2026 15:04".
QString WhenText(const QDateTime& when, const QDateTime& now);

class HistoryPane : public QWidget {
  Q_OBJECT

 public:
  explicit HistoryPane(QWidget* parent = nullptr);
  HistoryPane(const HistoryPane&) = delete;
  HistoryPane& operator=(const HistoryPane&) = delete;
  ~HistoryPane() override;

  void Show(const std::string& file);  // read again; "": it is in no file
  QListWidget& list() const { return *list_; }

 protected:
  void changeEvent(QEvent* event) override;  // the colours: again

 signals:
  // Back to this one (doc::Version::path); when: as it is shown.
  void Wanted(const std::string& version, const QString& when);

 private:
  void Ask();

  QLabel* note_;
  QListWidget* list_;
  QPushButton* back_;
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_HISTORY_HISTORY_H_
