// metricspane.h – a run's numbers: charts of the numbers chosen, over the
// elements chosen, and the last sample as a table.
// Secret (C37, the panels): which numbers and elements are drawn and how
// (a chart a number, side by side; a line an element, in its own colour), what
// a hover shows, and which columns the table leaves out. What the numbers mean
// and how they are written are doc.trend's.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_PANES_METRICSPANE_H_
#define GPS_V3_UI_PANES_METRICSPANE_H_

#include <set>
#include <string>
#include <vector>

#include <QObject>
#include <QWidget>

#include "doc/trend/trend.h"

class QHBoxLayout;
class QTableWidget;
class QToolButton;

namespace gps::ui {

class MetricsPane : public QWidget {
  Q_OBJECT

 public:
  explicit MetricsPane(QWidget* parent = nullptr);
  MetricsPane(const MetricsPane&) = delete;
  MetricsPane& operator=(const MetricsPane&) = delete;
  ~MetricsPane() override;

  void Clear();  // a run starts
  void Show(const doc::Trend& trend);
  int rows() const;
  // A chart for the number, or none; throughput and processing at first.
  void Watch(doc::Metric metric, bool on);
  std::vector<doc::Metric> Watched() const;
  // An element's line on every chart, or none; all are drawn at first.
  void Draw(const std::string& element, bool on);
  // A line drawn over the others, the rest faded; "" for none.
  void Highlight(const std::string& element);

 private:
  void Redraw();     // the charts, for the numbers and elements chosen
  void FillTable();  // the last sample; a column nothing knows is left out
  void AddElement(const std::string& element);  // its chip

  doc::Trend trend_;
  std::vector<doc::Metric> watched_;
  std::set<std::string> hidden_;  // elements not drawn
  std::string highlighted_;
  std::vector<QToolButton*> metric_chips_;
  QHBoxLayout* element_chips_;
  QHBoxLayout* charts_;
  QTableWidget* table_;
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_PANES_METRICSPANE_H_
