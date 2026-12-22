// wayview.h – the way a buffer takes through an element, drawn as steps.
// Inside ui.elementstudio.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_ELEMENTSTUDIO_WAYVIEW_H_
#define GPS_V3_UI_ELEMENTSTUDIO_WAYVIEW_H_

#include <vector>

#include <QPointF>
#include <QSize>
#include <QWidget>

#include "forge/way/way.h"

class QEvent;
class QMouseEvent;
class QPaintEvent;

namespace gps::ui {

class WayView : public QWidget {
  Q_OBJECT

 public:
  explicit WayView(QWidget* parent = nullptr);
  WayView(const WayView&) = delete;
  WayView& operator=(const WayView&) = delete;
  ~WayView() override;

  void Show(const std::vector<forge::WayStep>& steps);
  void Choose(int line);  // the script's
  int steps() const { return static_cast<int>(steps_.size()); }
  int chosen() const { return chosen_; }

  QSize sizeHint() const override;

 signals:
  void LineChosen(int line);

 protected:
  void changeEvent(QEvent* event) override;
  bool event(QEvent* event) override;  // a step's words, whole
  void mousePressEvent(QMouseEvent* event) override;
  void paintEvent(QPaintEvent* event) override;

 private:
  const forge::WayStep* StepAt(QPointF at) const;

  std::vector<forge::WayStep> steps_;
  int chosen_ = 0;
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_ELEMENTSTUDIO_WAYVIEW_H_
