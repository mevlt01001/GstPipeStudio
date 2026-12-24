// findbar.h – finds boxes of the pipeline by what is typed.
// Secret: how what fits is shown (it is lit, the rest fades) and gone through
// (Enter the next, Shift+Enter the one before, Esc the end).
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_FINDBAR_FINDBAR_H_
#define GPS_UI_FINDBAR_FINDBAR_H_

#include <functional>
#include <string>
#include <vector>

#include <QFrame>
#include <QObject>

#include "model/graph/graph.h"

class QEvent;
class QLabel;
class QToolButton;
class QWidget;

namespace gps::qtui {
class SearchField;
}

namespace gps::ui {

class CanvasView;

class FindBar : public QFrame {
  Q_OBJECT

 public:
  // graph: the document's, as it is when it is asked.
  FindBar(CanvasView* canvas, std::function<const model::Graph&()> graph,
          QWidget* parent = nullptr);
  void Open();
  void Close();
  void Again();  // the document changed: what fits now

 signals:
  void Turned();  // to another box: it is selected
  void Closed();

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override;

 private:
  void Look();  // for what is typed
  void Tell();
  void Turn(int by);

  CanvasView* canvas_;
  std::function<const model::Graph&()> graph_;
  qtui::SearchField* field_;
  QLabel* count_;
  QToolButton* before_;
  QToolButton* next_;
  std::vector<std::string> found_;
  int at_ = -1;  // of them: the one turned to; -1: none yet
};

}  // namespace gps::ui

#endif  // GPS_UI_FINDBAR_FINDBAR_H_
