// blocksview.h – a script's blocks, read and changed by hand.
// Secret (C37, the blocks): how blocks look, are hit and are dragged, and how a
// slot is written in. What a change makes of the script is forge.blocks'
// (edit.h); whether that script is right, the studio asks the language.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_BLOCKSVIEW_BLOCKSVIEW_H_
#define GPS_V3_UI_BLOCKSVIEW_BLOCKSVIEW_H_

#include <optional>
#include <set>
#include <string>

#include <QPoint>
#include <QPointF>
#include <QRectF>
#include <QSize>
#include <QWidget>

#include "ui/blocksview/blockart.h"

class QContextMenuEvent;
class QDragEnterEvent;
class QDragLeaveEvent;
class QDragMoveEvent;
class QDropEvent;
class QEvent;
class QKeyEvent;
class QMimeData;
class QMouseEvent;
class QPaintEvent;

namespace gps::ui {

class BlocksView : public QWidget {
  Q_OBJECT

 public:
  explicit BlocksView(QWidget* parent = nullptr);
  BlocksView(const BlocksView&) = delete;
  BlocksView& operator=(const BlocksView&) = delete;
  ~BlocksView() override;

  void Show(const std::string& blocks);  // forge::BlocksOf's JSON
  void Choose(int line);                 // the script's; 0: none
  void SetBad(const std::set<int>& lines);
  // A palette's entry after the chosen block, or at the end of the work.
  void Add(const std::string& entry);
  void TakeChosen();  // the chosen block away

  // Where a block or a slot is, for tests: nullopt when there is none.
  std::optional<QRectF> RectOf(const std::string& pointer) const;

  QSize sizeHint() const override;

 signals:
  void Changed(const std::string& script);  // the script the blocks now are
  void Refused(const std::string& why);
  void LineChosen(int line);

 protected:
  void changeEvent(QEvent* event) override;
  void contextMenuEvent(QContextMenuEvent* event) override;
  void dragEnterEvent(QDragEnterEvent* event) override;
  void dragLeaveEvent(QDragLeaveEvent* event) override;
  void dragMoveEvent(QDragMoveEvent* event) override;
  void dropEvent(QDropEvent* event) override;
  void keyPressEvent(QKeyEvent* event) override;
  void mouseDoubleClickEvent(QMouseEvent* event) override;
  void mouseMoveEvent(QMouseEvent* event) override;
  void mousePressEvent(QMouseEvent* event) override;
  void mouseReleaseEvent(QMouseEvent* event) override;
  void paintEvent(QPaintEvent* event) override;

 private:
  struct Target {         // where what is dragged would go
    std::string pointer;  // a body, or a slot
    int index = -1;       // in the body; -1: a slot
    QRectF mark;
  };
  void Lay();
  const BlockArt::Head* HeadAt(QPointF at) const;
  const BlockArt::Slot* SlotAt(QPointF at) const;  // the innermost
  const BlockArt::Head* Chosen() const;
  std::optional<Target> TargetOf(const QMimeData& data, QPointF at) const;
  void Write(const BlockArt::Slot& slot);  // an editor over it
  template <class Answer>
  void Tell(const Answer& answer);

  std::string blocks_;
  BlockArt art_;
  int chosen_ = 0;
  std::set<int> bad_;
  std::optional<QPoint> pressed_;
  std::optional<Target> target_;
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_BLOCKSVIEW_BLOCKSVIEW_H_
