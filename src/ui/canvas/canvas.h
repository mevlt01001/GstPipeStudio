// canvas.h – the document drawn and edited by hand.
// Secret (C37, the canvas): how boxes, pads and links look and are hit, and
// how a drag becomes a link, a move or a selection. It knows what to draw, not
// what is right: the window gives what is asked to doc::Editor, which takes it
// or says why not.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_CANVAS_CANVAS_H_
#define GPS_V3_UI_CANVAS_CANVAS_H_

#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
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
#include "layoutengine/layoutengine.h"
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
class QGraphicsRectItem;
class QLabel;
class QPainter;
class QResizeEvent;
class QGraphicsPathItem;
class QKeyEvent;
class QMouseEvent;
class QWheelEvent;
class QWidget;

namespace gps::ui {

// Two or more elements or references.
using Boxes = std::set<std::string>;
// Nothing, an element or a reference (its name), a link (its src pad), or
// several boxes.
using Selection =
    std::variant<std::monostate, std::string, model::SrcPadKey, Boxes>;
// The boxes of it: none, one or several.
Boxes BoxesIn(const Selection& selection);
Selection Of(const Boxes& boxes);  // the other way

// Where every box goes, for the sizes they are drawn in. by_hand: the view
// stays where it is when they change.
struct Layout {
  std::map<std::string, layoutengine::Placed> places;
  bool by_hand = false;
};
using Placer = std::function<Layout(
    const model::Graph&, const std::map<std::string, doc::BoxSize>&)>;
// The pads of each box: an element's templates, a reference's open pads
// (doc::OpenPads). A pad a link names that is not here is drawn too.
using Pads = doc::Pads;
// Lines drawn under a box (a run's numbers), by box.
using Notes = std::map<std::string, std::vector<std::string>>;

// Short lines beside a link's middle, and all of it where the mouse rests.
struct LinkNote {
  std::vector<std::string> lines;
  std::string help;
};
using LinkNotes = std::map<model::SrcPadKey, LinkNote>;

class CanvasView : public QGraphicsView {
  Q_OBJECT

 public:
  explicit CanvasView(QWidget* parent = nullptr);
  CanvasView(const CanvasView&) = delete;
  CanvasView& operator=(const CanvasView&) = delete;
  ~CanvasView() override;

  void SetPlacer(Placer placer) { placer_ = std::move(placer); }  // before Show
  // Draws it anew; a selection that is gone is told as Selected(nothing).
  void Show(const model::Graph& graph, const Pads& pads);
  // Lines under the boxes until the next ShowNotes; {} takes them away. The
  // boxes are placed anew to make room. help: said where the mouse rests on
  // them.
  void ShowNotes(const Notes& notes, const std::string& help = "");
  // Until the next ShowLinkNotes. One that would lie over a box or another is
  // not drawn; its help is still said.
  void ShowLinkNotes(const LinkNotes& notes);
  void Redraw();  // the same document: its places changed
  void Select(const Selection& selection);  // and shows it; no Selected
  void SelectAll();                         // told as Selected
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
  // The boxes were dragged this far (in the scene). They are drawn back where
  // the placer has them until it says otherwise.
  void Moved(const gps::ui::Boxes& boxes, double dx, double dy);
  // From a list; on: the box or the link it was let go over; at: where, in the
  // scene.
  void Dropped(const gps::qtui::Dragged& what, const gps::ui::Selection& on,
               QPointF at);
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
    QGraphicsRectItem* item = nullptr;
  };

  void MoveTo(QPointF at);
  void MarkTo(QPointF at);
  bool StopDrag();  // whatever is dragged is let go of; false: nothing was
  void Bound(bool by_hand);  // how far the view goes
  const Box* BoxAt(QPointF point) const;
  const Row* PadAt(QPointF point, const Box** box) const;
  const Link* LinkAt(QPointF point) const;
  Selection Under(QPointF point) const;
  void Hover(const Selection& over);  // where a dragged one would go
  QString TipAt(QPointF point) const;
  void DrawLinkNotes();
  void PlaceOverlays();
  const Box* FindBox(const std::string& id) const;
  void Choose(const Selection& selection);  // Select, and told if it changed
  void Paint();                             // the selection's look

  QGraphicsScene scene_;
  model::Graph graph_;  // what Show drew, to draw it again with notes
  Pads pads_;
  Notes notes_;
  LinkNotes link_notes_;
  std::vector<Box> boxes_;
  std::vector<Link> links_;
  Selection selection_;
  Selection over_;  // a dragged one is over it
  std::string notes_help_;
  std::optional<Drag> drag_;
  std::optional<Move> move_;
  std::optional<Marquee> marquee_;
  std::optional<QPoint> pan_;  // the middle button's last place
  Placer placer_;
  bool flowing_ = false;
  double flow_ = 0;  // the dashes' offset
  QTimer flow_timer_;
  QWidget* zoom_bar_;  // −, the zoom, +, fit
  QLabel* zoom_label_;
  QWidget* begin_;  // on the empty canvas: how to begin
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_CANVAS_CANVAS_H_
