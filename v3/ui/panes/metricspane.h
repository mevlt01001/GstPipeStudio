// metricspane.h – a run's numbers: the last sample as a table, one number's
// trend as lines.
// Secret (C37, the panels): the columns, which element and number the chart
// draws, and how it is drawn. The numbers are doc.trend's.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_PANES_METRICSPANE_H_
#define GPS_V3_UI_PANES_METRICSPANE_H_

#include <QObject>
#include <QWidget>

#include "doc/trend/trend.h"

class QComboBox;
class QTableWidget;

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

 private:
  void Draw();  // the chart, for the element and number chosen

  doc::Trend trend_;
  QComboBox* element_;
  QComboBox* metric_;
  QWidget* chart_;
  QTableWidget* table_;
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_PANES_METRICSPANE_H_
