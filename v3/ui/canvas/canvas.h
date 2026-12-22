// canvas.h – the document drawn and edited by hand.
// Secret (C37, the canvas): how boxes, pads and links look and are hit, and
// how a drag becomes a link. It knows what to draw, not what is right: the
// window gives what is asked to doc::Editor, which takes it or says why not.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_CANVAS_CANVAS_H_
#define GPS_V3_UI_CANVAS_CANVAS_H_

#include <map>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include <QGraphicsScene>
#include <QGraphicsView>
#include <QObject>
#include <QPoint>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QTimer>

#include "doc/diagram/diagram.h"
#include "model/catalog/catalog.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"
#include "qtui/dragged.h"

class QContextMenuEvent;
class QDragEnterEvent;
class QDragLeaveEvent;
class QDragMoveEvent;
class QDropEvent;
class QEvent;
class QLabel;
class QPainter;
class QResizeEvent;
class QGraphicsPathItem;
class QKeyEvent;
class QMouseEvent;
class QWheelEvent;
class QWidget;

namespace gps::ui {

// Nothing, an element or a reference (its name), or a link (its src pad).
using Selection = std::variant<std::monostate, std::string, model::SrcPadKey>;
// The pads of each box: an element's templates, a reference's open pads
// (doc::OpenPads). A pad a link names that is not here is drawn too.
using Pads = doc::Pads;
// Lines drawn under a box (a run's numbers), by box.
using Notes = std::map<std::string, std::vector<std::string>>;

class CanvasView : public QGraphicsView {
  Q_OBJECT

 public:
  explicit CanvasView(QWidget* parent = nullptr);
  CanvasView(const CanvasView&) = delete;
  CanvasView& operator=(const CanvasView&) = delete;
  ~CanvasView() override;

  // Draws it anew; a selection that is gone is told as Selected(nothing).
  void Show(const model::Graph& graph, const Pads& pads);
  // Lines under the boxes until the next ShowNotes; {} takes them away. The
  // boxes are placed anew to make room. help: said where the mouse rests on
  // them.
  void ShowNotes(const Notes& notes, const std::string& help = "");
  void Select(const Selection& selection);  // and shows it; no Selected
  // The links flow (dashes that move) while a pipeline runs.
  void Flow(bool on);
  bool Flowing() const { return flowing_; }
  // 1 is life size; kept between 25% and 300%. Fit shows every box.
  void Zoom(double factor);
  void ZoomBy(double steps);  // a press of + or -, a notch of the wheel
  double ZoomLevel() const;
  void Fit();
  const Selection& selection() const { return selection_; }

  // Where a pad's dot or a selection is, in the view's coordinates (the
  // window's hints, and tests).
  std::optional<QPoint> PadPoint(const std::string& box,
                                 const std::string& pad) const;
  std::optional<QPoint> Where(const Selection& selection) const;

 signals:
  void Selected(const gps::ui::Selection& selection);
  // sink_pad "": the box, not one of its pads.
  void LinkWanted(const std::string& src, const std::string& src_pad,
                  const std::string& sink, const std::string& sink_pad);
  void DeleteWanted(const gps::ui::Selection& selection);
  void OpenWanted(const std::string& box);  // a double click on it
  // From a list; on: the box or the link it was let go over.
  void Dropped(const gps::qtui::Dragged& what, const gps::ui::Selection& on);
  // A src pad was clicked, or dragged to an empty place: what comes next?
  void FollowWanted(const std::string& box, const std::string& pad);
  void BeginWanted();  // the empty canvas's buttons: a test picture,
  void OwnWanted();    // an element of one's own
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
  void resizeEvent(QResizeEvent* event) override;  // the zoom keeps its corner

 private:
  struct Row {
    std::string pad;
    bool is_src = false;
    QPointF dot;        // in the scene
    bool next = false;  // a src pad no link names: a "+" stands beside it
  };
  struct Box {
    std::string id;
    QRectF rect;
    std::vector<Row> rows;
    QGraphicsPathItem* frame = nullptr;
    QRectF notes = {};
  };
  struct Link {
    model::SrcPadKey src;
    QGraphicsPathItem* item = nullptr;
  };
  struct Drag {
    std::string box;
    std::string pad;
    QPointF from;
    QGraphicsPathItem* line = nullptr;
  };

  const Box* BoxAt(QPointF point) const;
  const Row* PadAt(QPointF point, const Box** box) const;
  const Link* LinkAt(QPointF point) const;
  Selection Under(QPointF point) const;
  void Hover(const Selection& over);  // where a dragged one would go
  QString TipAt(QPointF point) const;
  void PlaceOverlays();
  const Box* FindBox(const std::string& id) const;
  void Choose(const Selection& selection);  // Select, and told if it changed
  void Paint();                             // the selection's look

  QGraphicsScene scene_;
  model::Graph graph_;  // what Show drew, to draw it again with notes
  Pads pads_;
  Notes notes_;
  std::vector<Box> boxes_;
  std::vector<Link> links_;
  Selection selection_;
  Selection over_;  // a dragged one is over it
  std::string notes_help_;
  std::optional<Drag> drag_;
  bool flowing_ = false;
  double flow_ = 0;  // the dashes' offset
  QTimer flow_timer_;
  QWidget* zoom_bar_;  // −, the zoom, +, fit
  QLabel* zoom_label_;
  QWidget* begin_;  // on the empty canvas: how to begin
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_CANVAS_CANVAS_H_
