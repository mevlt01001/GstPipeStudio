// chart.h – one number of a run over time, a line for each element.
// Secret: how it is drawn (the newest at the right, a gap where nothing is
// known, round numbers beside it) and what is told of the time under the mouse.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_CHART_CHART_H_
#define GPS_UI_CHART_CHART_H_

#include <string>
#include <vector>

#include <QObject>
#include <QPointF>
#include <QRectF>
#include <QWidget>

#include "doc/trend/trend.h"

class QEvent;
class QMouseEvent;
class QPainter;
class QPaintEvent;

namespace gps::ui {

class Chart : public QWidget {
  Q_OBJECT

 public:
  explicit Chart(QWidget* parent = nullptr);

  // highlighted: drawn over the others, which fade; "": none.
  void Show(const doc::Trend& trend, doc::Metric metric,
            const std::string& highlighted);
  doc::Metric metric() const { return metric_; }

 protected:
  void paintEvent(QPaintEvent* event) override;
  void mouseMoveEvent(QMouseEvent* event) override;
  void leaveEvent(QEvent* event) override;

 private:
  struct Line {
    std::string element;
    int color = 0;
    std::vector<doc::Trend::Timed> points;
  };

  bool Measure();  // the time and the values it spans; false: nothing to draw
  QPointF At(double ms, double value) const;
  void DrawGrid(QPainter& p) const;
  void DrawLine(QPainter& p, const Line& line) const;
  void DrawTold(QPainter& p) const;  // of the time under the mouse

  doc::Metric metric_ = doc::Metric::kProcessing;
  std::vector<Line> lines_;
  std::string highlighted_;
  bool sampled_ = false;  // the run has said anything at all
  QRectF area_;
  double start_ = 0, end_ = 0, span_ = 1, top_ = 1;
  double mouse_x_ = -1;
};

}  // namespace gps::ui

#endif  // GPS_UI_CHART_CHART_H_
