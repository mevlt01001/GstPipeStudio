// livepane.h – what a run does, in numbers, while it plays and after.
// Secret: how they are laid out: what holds the run up on top, then a row for
// each element and a column for each number; the column chosen is drawn over
// time beside them, the row chosen is the line picked out. What the numbers
// are and mean is doc.trend's.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_PANES_LIVEPANE_H_
#define GPS_UI_PANES_LIVEPANE_H_

#include <string>
#include <vector>

#include <QObject>
#include <QWidget>

#include "doc/pace/pace.h"
#include "doc/trend/trend.h"

class QEvent;
class QLabel;
class QResizeEvent;
class QShowEvent;
class QTableWidget;

namespace gps::ui {

class Chart;

class LivePane : public QWidget {
  Q_OBJECT

 public:
  explicit LivePane(QWidget* parent = nullptr);
  LivePane(const LivePane&) = delete;
  LivePane& operator=(const LivePane&) = delete;
  ~LivePane() override;

  void Clear();  // another run, or another pipeline: no numbers
  void Show(const doc::Trend& trend);
  // What holds the run up, above the numbers, its row lit; {}: nothing does.
  void ShowFinding(const doc::Finding& finding);

  int rows() const;
  void Watch(doc::Metric metric);  // the number drawn over time
  doc::Metric Watched() const;
  void Highlight(const std::string& element);  // its line; "" for none

 signals:
  void ElementClicked(const std::string& element);  // a double click on a row

 protected:
  void changeEvent(QEvent* event) override;  // the colours: again
  void showEvent(QShowEvent* event) override;
  void resizeEvent(QResizeEvent* event) override;

 private:
  class Box;  // what holds it up

  void Fill();  // while it is looked at
  void FillTable();
  void GiveRoom();

  doc::Trend trend_;
  doc::Finding finding_;
  std::vector<doc::Metric> columns_;  // of the table, after the name
  doc::Metric watched_ = doc::Metric::kProcessing;
  std::string highlighted_;
  bool behind_ = false;  // it was not looked at when the numbers came
  Box* box_;
  QLabel* none_;
  QTableWidget* table_;
  Chart* chart_;
  QWidget* numbers_;  // the table and the chart
};

}  // namespace gps::ui

#endif  // GPS_UI_PANES_LIVEPANE_H_
