// canvas.h – the view of a document's pipeline, and the hands on it.
// Secret: what the mouse and the keys do on it (choose, move, link, drop, pan,
// zoom), which part of the drawing is seen when it, the view or what lies over
// the view changes, and how often a flowing link is drawn.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_CANVAS_CANVAS_H_
#define GPS_UI_CANVAS_CANVAS_H_

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>

#include <QGraphicsView>
#include <QImage>
#include <QObject>
#include <QPoint>
#include <QPointF>
#include <QSize>
#include <QString>
#include <QTimer>

#include "doc/arrangement/arrangement.h"
#include "doc/diagram/diagram.h"
#include "model/graph/graph.h"
#include "qtui/dragged.h"
#include "sight/sight.h"
#include "ui/drawing/drawing.h"

class QContextMenuEvent;
class QDragEnterEvent;
class QDragLeaveEvent;
class QDragMoveEvent;
class QDropEvent;
class QEvent;
class QHideEvent;
class QKeyEvent;
class QMouseEvent;
class QPainter;
class QRectF;
class QResizeEvent;
class QShowEvent;
class QWheelEvent;
class QWidget;

namespace gps::ui {

// Where every box goes, for the sizes they are drawn in, in rows no wider than
// width. by_hand: the user put them there, however wide the view is.
struct Layout {
  doc::Places places;
  bool by_hand = false;
};
using Placer = std::function<Layout(
    const model::Graph&, const std::map<std::string, doc::BoxSize>&, double)>;

class CanvasView : public QGraphicsView {
  Q_OBJECT

 public:
  explicit CanvasView(QWidget* parent = nullptr);
  CanvasView(const CanvasView&) = delete;
  CanvasView& operator=(const CanvasView&) = delete;
  ~CanvasView() override;

  void SetPlacer(Placer placer) { placer_ = std::move(placer); }  // before Show
  // Draws it anew; a selection that is gone is told as Selected(nothing).
  void Show(const model::Graph& graph, const Pads& pads, const Kinds& kinds);
  void Redraw();  // the same document: its places changed
  // What a run and a check say of it, until they are told again (ui.drawing).
  void ShowPaces(const Paces& paces);
  void ShowMarks(const Marks& marks) { drawing_.ShowMarks(marks); }
  void ShowWords(const LinkNotes& notes) { drawing_.ShowWords(notes); }
  void Light(const std::optional<Boxes>& boxes) { drawing_.Light(boxes); }

  void Select(const Selection& selection);  // and reveals it; no Selected
  void Reveal(const Selection& selection);  // the view turns to it
  void SelectAll();                         // told as Selected
  const Selection& selection() const { return selection_; }
  // A button is down on it, or was and may be the first of two: what a
  // selection opens waits for LetGo.
  bool held() const { return pressed_ || let_go_.isActive(); }

  // It runs: something passes along the links. They move while they are seen
  // and the desktop lets things move.
  void Flow(bool on);
  bool Flowing() const { return flowing_; }

  // 1 is life size. Until the user turns to a part of it, the whole pipeline
  // is seen, however the view changes, unless it would be too small to read.
  void Zoom(double factor);
  void ZoomBy(double steps);  // a press of + or -, a notch of the wheel
  double ZoomLevel() const;
  void Fit();   // all of it, however small, and from now on again
  void Open();  // another document: as Fit, not smaller than it can be read
  // Something lies over it: this wide at its right, this high at its foot. What
  // is selected is not left under it.
  void Cover(int right, int foot);
  // All of it as it is drawn now, nothing chosen, at twice its size.
  QImage Picture();

  bool empty() const { return drawing_.empty(); }
  const Drawing& drawing() const { return drawing_; }
  // Where a pad's dot or a selection is, in the view's coordinates (the
  // window's hints, and tests).
  std::optional<QPoint> PadPoint(const std::string& box,
                                 const std::string& pad) const;
  std::optional<QPoint> Where(const Selection& selection) const;

 signals:
  void Selected(const gps::ui::Selection& selection);
  void LetGo();
  void Seen();  // another part of it, or in another size
  // sink_pad "": the box, not one of its pads.
  void LinkWanted(const std::string& src, const std::string& src_pad,
                  const std::string& sink, const std::string& sink_pad);
  void DeleteWanted(const gps::ui::Selection& selection);
  void OpenWanted(const std::string& box);  // a double click on it
  // The boxes were dragged this far (in the scene). They are drawn back where
  // the placer has them until it says otherwise.
  void Moved(const gps::ui::Boxes& boxes, double dx, double dy);
  // From a list; on: the box or the link it was let go over; at: where, in the
  // scene.
  void Dropped(const gps::qtui::Dragged& what, const gps::ui::Selection& on,
               QPointF at);
  // A src pad was clicked, or dragged to an empty place: what comes next?
  void FollowWanted(const std::string& box, const std::string& pad);
  // A right click; what is under it is selected by then.
  void MenuWanted(const QPoint& global);

 protected:
  void mousePressEvent(QMouseEvent* event) override;
  void mouseMoveEvent(QMouseEvent* event) override;
  void mouseReleaseEvent(QMouseEvent* event) override;
  void mouseDoubleClickEvent(QMouseEvent* event) override;
  void keyPressEvent(QKeyEvent* event) override;
  void wheelEvent(QWheelEvent* event) override;
  void changeEvent(QEvent* event) override;  // the colours: drawn again
  void dragEnterEvent(QDragEnterEvent* event) override;
  void dragMoveEvent(QDragMoveEvent* event) override;
  void dragLeaveEvent(QDragLeaveEvent* event) override;
  void dropEvent(QDropEvent* event) override;
  void contextMenuEvent(QContextMenuEvent* event) override;
  bool viewportEvent(QEvent* event) override;  // its tooltips
  void drawBackground(QPainter* painter, const QRectF& rect) override;
  void resizeEvent(QResizeEvent* event) override;
  void showEvent(QShowEvent* event) override;
  void hideEvent(QHideEvent* event) override;

 private:
  struct Move {  // boxes dragged
    std::string grabbed;
    Boxes boxes;
    QPointF from;     // the mouse, in the scene
    QPointF corner;   // the grabbed box's
    QPointF by;       // so far
    bool on = false;  // far enough from the press to be a drag
  };
  struct Marquee {  // boxes selected by a rectangle
    QPointF from;
    Boxes with;  // selected before, and kept
  };

  void Place();                  // every box where the placer has it
  void PlaceAnew();              // after a change of the width: if it differs
  double WidthOfRows() const;    // for the placer
  sight::View ViewSize() const;  // of what nothing lies over at the foot
  sight::Sight Now() const;      // what is seen
  void LookAt(sight::Sight sight);
  void Settle();  // what is to be seen now
  void ByHand();  // the user looks where he likes

  void MoveTo(QPointF at);
  void MarkTo(QPointF at);
  bool StopDrag();  // whatever is dragged is let go of; false: nothing was
  void Release(QPointF at);
  void TellLetGo();
  void Choose(const Selection& selection);  // Select, and told if it changed
  void Hover(const Selection& over);        // where a dragged one would go
  void Pass();  // the dashes go on, where they are seen
  void RunTimer();

  Drawing drawing_;
  model::Graph graph_;  // what Show drew, to place it again
  Placer placer_;
  double width_ = 0;  // the rows' when they were placed
  bool by_hand_ = false;

  bool whole_ = true;  // the user has not turned to a part of it
  double least_ = sight::kReadable;
  int covered_ = 0;
  int foot_ = 0;

  Selection selection_;
  Selection over_;  // a dragged one is over it
  std::optional<Drawing::Pad> link_from_;
  std::optional<Move> move_;
  std::optional<Marquee> marquee_;
  std::optional<QPoint> pan_;  // the middle button's last place
  bool pressed_ = false;
  std::string clicked_;  // the box the last press was on
  QTimer let_go_;

  bool flowing_ = false;
  bool moves_ = true;  // the desktop lets things move
  QTimer flow_timer_;
};

}  // namespace gps::ui

#endif  // GPS_UI_CANVAS_CANVAS_H_
