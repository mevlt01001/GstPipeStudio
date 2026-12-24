// stage.h – the canvas, and what floats over it.
// Secret: where each of them is (the inspector at the right, the zoom under it,
// what is looked for on top, how to begin in the middle), when the inspector
// comes and goes, and that the canvas knows what it hides.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_STAGE_STAGE_H_
#define GPS_UI_STAGE_STAGE_H_

#include <QObject>
#include <QWidget>

#include "doc/view/view.h"

class QResizeEvent;
class QToolButton;

namespace gps::ui {

class BeginPage;
class CanvasView;
class FindBar;
class Inspector;
class ZoomBar;

class Stage : public QWidget {
  Q_OBJECT

 public:
  Stage(CanvasView* canvas, FindBar* find, QWidget* parent = nullptr);
  Stage(const Stage&) = delete;
  Stage& operator=(const Stage&) = delete;
  ~Stage() override;

  Inspector& inspector() const { return *inspector_; }
  FindBar& find() const { return *find_; }
  BeginPage& begin() const { return *begin_; }
  // What is selected; nothing to show of it: the inspector goes. outside: the
  // document's parameters, which can be listed instead.
  void Show(const doc::Shown& shown, const doc::Values& outside);
  void ListOutside();

 signals:
  void Closed();  // the inspector, by the user: nothing is selected

 protected:
  void resizeEvent(QResizeEvent* event) override;

 private:
  class Shadow;  // under the inspector

  void Place();

  CanvasView* canvas_;
  Shadow* shadow_;
  Inspector* inspector_;
  FindBar* find_;
  ZoomBar* zoom_;
  BeginPage* begin_;
  QToolButton* outside_;  // there are parameters: opens their list
  doc::Values parameters_;
  bool listed_ = false;  // the parameters, not a selection
};

}  // namespace gps::ui

#endif  // GPS_UI_STAGE_STAGE_H_
