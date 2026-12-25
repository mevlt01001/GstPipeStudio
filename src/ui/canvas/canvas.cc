// canvas.cc – see canvas.h.
// SPDX-License-Identifier: MIT
#include "ui/canvas/canvas.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <string>
#include <variant>

#include <QApplication>
#include <QContextMenuEvent>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFrame>
#include <QGraphicsView>
#include <QHelpEvent>
#include <QHideEvent>
#include <QImage>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPen>
#include <QPoint>
#include <QPointF>
#include <QPolygonF>
#include <QRect>
#include <QRectF>
#include <QRegion>
#include <QResizeEvent>
#include <QScrollBar>
#include <QShowEvent>
#include <QString>
#include <QTimer>
#include <QToolTip>
#include <QTransform>
#include <QWheelEvent>
#include <QWidget>
#include <Qt>

#include "doc/diagram/diagram.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"
#include "qtui/dragged.h"
#include "qtui/motion.h"
#include "qtui/theme.h"
#include "routing/routing.h"
#include "sight/sight.h"
#include "ui/drawing/drawing.h"

namespace gps::ui {
namespace {

constexpr double kGrid = 18;        // between the canvas's dots
constexpr double kNoGrid = 0.5;     // smaller, they are too close
constexpr double kEdge = 24;        // round the rows
constexpr double kNarrowest = 200;  // the rows', however small the view
constexpr double kRoom = 2;         // pixels round what is seen
constexpr double kStays = 60;       // of the drawing, wherever one pans
constexpr int kFlowMs = 165;        // the dashes' steps: seen to go, and cheap
constexpr double kSnap = 6;  // near another's edge a dragged box jumps to it
constexpr double kZoomStep = 1.15;  // a wheel's notch, a button's press
constexpr double kNotch = 120;      // of a wheel, as Qt counts
constexpr double kLine = 1.0 / 20;  // of the view: what a wheel's line moves

routing::Rect RectOf(const QRectF& r) {
  return {r.x(), r.y(), r.width(), r.height()};
}

}  // namespace

CanvasView::CanvasView(QWidget* parent) : QGraphicsView(parent) {
  setScene(&drawing_);
  setRenderHint(QPainter::Antialiasing);
  setTransformationAnchor(QGraphicsView::NoAnchor);
  setResizeAnchor(QGraphicsView::NoAnchor);
  setCacheMode(QGraphicsView::CacheBackground);
  setFocusPolicy(Qt::StrongFocus);
  setFrameShape(QFrame::NoFrame);
  setAcceptDrops(true);
  connect(&flow_timer_, &QTimer::timeout, this, [this] { Pass(); });
  flow_timer_.setInterval(kFlowMs);
  let_go_.setSingleShot(true);
  connect(&let_go_, &QTimer::timeout, this, [this] { TellLetGo(); });
  for (QScrollBar* bar : {horizontalScrollBar(), verticalScrollBar()}) {
    connect(bar, &QScrollBar::sliderMoved, this, [this] { ByHand(); });
    connect(bar, &QScrollBar::sliderReleased, this, [this] { LookAt(Now()); });
  }
  placer_ = [](const model::Graph& graph,
               const std::map<std::string, doc::BoxSize>& sizes, double width) {
    return Layout{doc::Placement(graph, sizes, {}, width), false};
  };
}

CanvasView::~CanvasView() = default;

void CanvasView::Show(const model::Graph& graph, const Pads& pads,
                      const Kinds& kinds) {
  StopDrag();
  over_ = std::monostate{};
  graph_ = graph;
  drawing_.Show(graph, pads, kinds);
  Boxes there = BoxesIn(selection_);
  const auto were = there.size();
  std::erase_if(there, [&](const std::string& id) {
    return !drawing_.boxes().contains(id);
  });
  const auto* link = std::get_if<model::SrcPadKey>(&selection_);
  const bool gone = there.size() != were || (link && !drawing_.Has(*link));
  if (gone) selection_ = Of(there);
  Place();
  drawing_.Choose(selection_, over_);
  if (gone) emit Selected(selection_);
}

void CanvasView::Redraw() { Place(); }

void CanvasView::ShowPaces(const Paces& paces) {
  if (drawing_.ShowPaces(paces)) Place();
}

// ---- where the boxes are

double CanvasView::WidthOfRows() const {
  return std::max(width() - (2 * kEdge), kNarrowest);
}

void CanvasView::Place() {
  width_ = WidthOfRows();
  const Layout layout = placer_(graph_, drawing_.sizes(), width_);
  by_hand_ = layout.by_hand;
  drawing_.Put(layout.places);
  if (move_ && move_->on) drawing_.Lift(move_->boxes, move_->by);
  Settle();
}

void CanvasView::PlaceAnew() {
  if (by_hand_ || pressed_ || width_ == WidthOfRows()) return;
  Place();
}

// ---- which part of them is seen

sight::View CanvasView::ViewSize() const {
  return {static_cast<double>(width()), static_cast<double>(height() - foot_)};
}

double CanvasView::ZoomLevel() const { return transform().m11(); }

sight::Sight CanvasView::Now() const {
  const QPointF corner = mapToScene(QPoint(0, 0));
  return {ZoomLevel(), {corner.x(), corner.y()}};
}

void CanvasView::LookAt(sight::Sight sight) {
  const double wide = width() / sight.zoom;
  const double high = height() / sight.zoom;
  const QRectF all = drawing_.Extent();
  if (!all.isNull()) {  // a part of it stays in view, or it would be lost
    const double x = std::min(kStays / sight.zoom, all.width() / 2);
    const double y = std::min(kStays / sight.zoom, all.height() / 2);
    sight.corner.x =
        std::clamp(sight.corner.x, all.left() + x - wide, all.right() - x);
    sight.corner.y =
        std::clamp(sight.corner.y, all.top() + y - high, all.bottom() - y);
  }
  sight = OnPixels(sight);
  const QRectF seen(sight.corner.x, sight.corner.y, wide, high);
  // A scroll bar tells that there is more, and is there for that only.
  const auto more = [](bool is) {
    return is ? Qt::ScrollBarAlwaysOn : Qt::ScrollBarAlwaysOff;
  };
  setHorizontalScrollBarPolicy(
      more(all.left() < seen.left() || all.right() > seen.right()));
  setVerticalScrollBarPolicy(
      more(all.top() < seen.top() || all.bottom() > seen.bottom()));
  setTransform(QTransform::fromScale(sight.zoom, sight.zoom));
  // With a little room round what is seen: where the scene just fills it, Qt
  // puts it in the middle, by its own rounding.
  const double room = kRoom / sight.zoom;
  setSceneRect(all.adjusted(-kEdge, -kEdge, kEdge, kEdge) |
               seen.adjusted(-room, -room, room, room));
  const QPoint off = mapFromScene(seen.topLeft());
  horizontalScrollBar()->setValue(horizontalScrollBar()->value() + off.x());
  verticalScrollBar()->setValue(verticalScrollBar()->value() + off.y());
  emit Seen();
}

void CanvasView::Settle() {
  if (pressed_) return;  // not under a hand
  sight::Sight sight = Now();
  const sight::View view = ViewSize();
  const bool whole = whole_ && !by_hand_;  // nothing jumps after a hand
  if (const QRectF all = drawing_.Extent(); whole && !all.isNull()) {
    // What is seen stays where it is, as long as it is all there.
    if (sight.zoom != 1 || !Sees(sight, view, RectOf(all))) {
      sight = Whole(RectOf(all), view, least_);
    }
  }
  const auto chosen = drawing_.RectOf(selection_);
  if (chosen && (whole || covered_ > 0)) {
    sight =
        Toward(RectOf(*chosen), {view.width - covered_, view.height}, sight);
  }
  LookAt(sight);
}

void CanvasView::ByHand() { whole_ = false; }

void CanvasView::Cover(int right, int foot) {
  if (right == covered_ && foot == foot_) return;
  covered_ = right;
  foot_ = foot;
  Settle();
}

void CanvasView::Open() {
  whole_ = true;
  least_ = sight::kReadable;
  const QRectF all = drawing_.Extent();
  LookAt(all.isNull() ? sight::Sight{}
                      : Whole(RectOf(all), ViewSize(), least_));
  Settle();
}

void CanvasView::Fit() {
  Open();
  if (Sees(Now(), ViewSize(), RectOf(drawing_.Extent()))) return;
  least_ = sight::kSmallest;
  Settle();
}

void CanvasView::Zoom(double factor) {
  ByHand();
  const QPoint middle((width() - covered_) / 2, (height() - foot_) / 2);
  LookAt(Zoomed(
      Now(), factor,
      {static_cast<double>(middle.x()), static_cast<double>(middle.y())}));
}

void CanvasView::ZoomBy(double steps) {
  Zoom(ZoomLevel() * std::pow(kZoomStep, steps));
}

void CanvasView::wheelEvent(QWheelEvent* event) {
  event->accept();
  if (event->modifiers() & Qt::ControlModifier) {
    ByHand();
    const double steps = event->angleDelta().y() / kNotch;
    LookAt(Zoomed(Now(), ZoomLevel() * std::pow(kZoomStep, steps),
                  {event->position().x(), event->position().y()}));
    return;
  }
  QPointF turned = QPointF(event->angleDelta()) / kNotch;
  if (event->modifiers() & Qt::ShiftModifier && turned.x() == 0) {
    turned = turned.transposed();  // a wheel that turns one way only
  }
  const double lines = QApplication::wheelScrollLines() * kLine;
  const sight::View view{ViewSize().width - covered_, ViewSize().height};
  const sight::Sight now = Now();
  const sight::Sight to = Scrolled(
      RectOf(drawing_.Extent()), view, now,
      {-turned.x() * lines * view.width, -turned.y() * lines * view.height});
  if (to.corner.x == now.corner.x && to.corner.y == now.corner.y) return;
  ByHand();
  LookAt(to);
}

void CanvasView::resizeEvent(QResizeEvent* event) {
  QGraphicsView::resizeEvent(event);
  if (event->size() == event->oldSize()) return;
  PlaceAnew();
  Settle();
}

// ---- what is chosen

void CanvasView::Select(const Selection& selection) {
  selection_ = selection;
  drawing_.Choose(selection_, over_);
  Reveal(selection);
}

void CanvasView::Reveal(const Selection& selection) {
  const auto rect = drawing_.RectOf(selection);
  if (!rect) return;
  const sight::View view{ViewSize().width - covered_, ViewSize().height};
  if (Sees(Now(), view, RectOf(*rect))) return;
  ByHand();  // turned to it, and not back again by itself
  LookAt(Toward(RectOf(*rect), view, Now()));
}

void CanvasView::SelectAll() { Choose(Of(drawing_.boxes())); }

void CanvasView::Choose(const Selection& selection) {
  if (selection == selection_) return;
  selection_ = selection;
  drawing_.Choose(selection_, over_);
  emit Selected(selection_);
}

void CanvasView::Hover(const Selection& over) {
  if (over == over_) return;
  over_ = over;
  drawing_.Choose(selection_, over_);
}

std::optional<QPoint> CanvasView::PadPoint(const std::string& box,
                                           const std::string& pad) const {
  const auto dot = drawing_.DotOf(box, pad);
  return dot ? std::optional(mapFromScene(*dot)) : std::nullopt;
}

std::optional<QPoint> CanvasView::Where(const Selection& selection) const {
  if (const auto* key = std::get_if<model::SrcPadKey>(&selection)) {
    const auto at = drawing_.MiddleOf(*key);
    return at ? std::optional(mapFromScene(*at)) : std::nullopt;
  }
  const Boxes boxes = BoxesIn(selection);
  if (boxes.empty()) return std::nullopt;
  const auto rect = drawing_.RectOf(*boxes.begin());
  if (!rect) return std::nullopt;
  return mapFromScene(rect->topLeft() + QPointF(rect->width() / 2, 20));
}

// ---- the mouse

void CanvasView::mousePressEvent(QMouseEvent* event) {
  if (event->button() == Qt::MiddleButton) {
    pan_ = event->position().toPoint();
    viewport()->setCursor(Qt::ClosedHandCursor);
    return;
  }
  if (event->button() != Qt::LeftButton) {
    QGraphicsView::mousePressEvent(event);
    return;
  }
  pressed_ = true;
  let_go_.stop();
  clicked_.clear();
  const QPointF at = mapToScene(event->position().toPoint());
  const bool more =
      event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier);
  if (const auto pad = drawing_.PadAt(at); pad && pad->is_src) {
    link_from_ = pad;
    return;
  }
  if (const auto id = drawing_.BoxAt(at)) {
    clicked_ = *id;
    Boxes boxes = BoxesIn(selection_);
    if (more) {  // one more, or one less
      if (boxes.erase(*id) == 0) boxes.insert(*id);
      Choose(Of(boxes));
      return;
    }
    if (!boxes.contains(*id)) boxes = {*id};
    Choose(Of(boxes));
    move_ = Move{*id, boxes, at, drawing_.RectOf(*id)->topLeft(), {}};
    return;
  }
  if (const auto link = drawing_.LinkAt(at)) {
    Choose(*link);
    return;
  }
  marquee_ = Marquee{at, more ? BoxesIn(selection_) : Boxes{}};
  if (!more) Choose(std::monostate{});
}

void CanvasView::mouseMoveEvent(QMouseEvent* event) {
  const QPoint here = event->position().toPoint();
  const QPointF at = mapToScene(here);
  if (pan_) {
    const QPointF by = QPointF(here - *pan_) / ZoomLevel();
    pan_ = here;
    ByHand();
    sight::Sight sight = Now();
    sight.corner.x -= by.x();
    sight.corner.y -= by.y();
    LookAt(sight);
  } else if (move_) {
    if (!move_->on && (here - mapFromScene(move_->from)).manhattanLength() <
                          QApplication::startDragDistance()) {
      return;
    }
    move_->on = true;
    MoveTo(at);
  } else if (marquee_) {
    MarkTo(at);
  } else if (link_from_) {
    drawing_.ShowDrawn(link_from_->dot, at);
  } else {
    QGraphicsView::mouseMoveEvent(event);
  }
}

void CanvasView::MoveTo(QPointF at) {
  QPointF corner = move_->corner + (at - move_->from);
  // Beside another box's edge it jumps to it: in line, its links are straight.
  double nearest_x = kSnap / ZoomLevel();
  double nearest_y = nearest_x;
  const QPointF wanted = corner;
  for (const std::string& id : drawing_.boxes()) {
    if (move_->boxes.contains(id)) continue;
    const QPointF other = drawing_.RectOf(id)->topLeft();
    const QPointF away = other - wanted;
    if (std::abs(away.x()) < nearest_x) {
      nearest_x = std::abs(away.x());
      corner.setX(other.x());
    }
    if (std::abs(away.y()) < nearest_y) {
      nearest_y = std::abs(away.y());
      corner.setY(other.y());
    }
  }
  move_->by = corner - move_->corner;
  drawing_.Lift(move_->boxes, move_->by);
}

void CanvasView::MarkTo(QPointF at) {
  const QRectF area = QRectF(marquee_->from, at).normalized();
  drawing_.ShowBand(area);
  Boxes boxes = marquee_->with;
  boxes.merge(drawing_.In(area));
  Choose(Of(boxes));
}

QImage CanvasView::Picture() {
  constexpr double kMargin = 24;
  constexpr int kScale = 2;
  const QRectF area =
      drawing_.Extent().adjusted(-kMargin, -kMargin, kMargin, kMargin);
  QImage image((area.size() * kScale).toSize(), QImage::Format_RGB32);
  image.fill(qtui::Current().background);
  drawing_.Choose(std::monostate{}, std::monostate{});
  QPainter painter(&image);
  painter.setRenderHint(QPainter::Antialiasing);
  drawing_.render(&painter, QRectF(image.rect()), area);
  drawing_.Choose(selection_, over_);
  return image;
}

bool CanvasView::StopDrag() {
  const bool dragged = link_from_ || (move_ && move_->on) || marquee_;
  if (move_ && move_->on) drawing_.Lift(move_->boxes, {});
  drawing_.ShowDrawn(std::nullopt);
  drawing_.ShowBand(std::nullopt);
  link_from_.reset();
  marquee_.reset();
  move_.reset();
  return dragged;
}

void CanvasView::mouseReleaseEvent(QMouseEvent* event) {
  if (event->button() == Qt::MiddleButton) {
    pan_.reset();
    viewport()->unsetCursor();
    return;
  }
  if (event->button() != Qt::LeftButton) {
    QGraphicsView::mouseReleaseEvent(event);
    return;
  }
  // The first of two clicks on a template's box: what opens now would come
  // under the second.
  const auto* id = std::get_if<std::string>(&selection_);
  const bool opens = move_ && !move_->on && id && !graph_.Find(*id);
  Release(mapToScene(event->position().toPoint()));
  pressed_ = false;
  if (opens) {
    let_go_.start(QApplication::doubleClickInterval());
  } else {
    TellLetGo();
  }
}

void CanvasView::TellLetGo() {
  Settle();
  emit LetGo();
}

void CanvasView::Release(QPointF at) {
  if (move_) {
    const Move move = *move_;
    move_.reset();
    if (move.on) {
      emit Moved(move.boxes, move.by.x(), move.by.y());
      Place();
    } else {
      Choose(move.grabbed);  // a click: of several, this one
    }
    return;
  }
  const std::optional<Drawing::Pad> from = link_from_;
  StopDrag();
  if (!from) return;
  const auto pad = drawing_.PadAt(at);
  if (pad && !pad->is_src) {
    emit LinkWanted(from->box, from->name, pad->box, pad->name);
  } else if (const auto id = drawing_.BoxAt(at); id && !pad) {
    if (*id != from->box) emit LinkWanted(from->box, from->name, *id, "");
  } else {
    emit FollowWanted(from->box, from->name);  // a click, or nothing there
  }
}

void CanvasView::mouseDoubleClickEvent(QMouseEvent* event) {
  if (event->button() != Qt::LeftButton) {
    QGraphicsView::mouseDoubleClickEvent(event);
    return;
  }
  // The one that was clicked first: the view may have moved since.
  const QPointF at = mapToScene(event->position().toPoint());
  const std::string id =
      clicked_.empty() ? drawing_.BoxAt(at).value_or("") : clicked_;
  if (id.empty() || drawing_.PadAt(at)) {
    mousePressEvent(event);  // two quick clicks, on a pad or on nothing
    return;
  }
  let_go_.stop();
  emit OpenWanted(id);
  TellLetGo();
}

// ---- from the lists

void CanvasView::dragEnterEvent(QDragEnterEvent* event) {
  event->setAccepted(qtui::DraggedIn(*event->mimeData()).has_value());
}

void CanvasView::dragMoveEvent(QDragMoveEvent* event) {
  if (!qtui::DraggedIn(*event->mimeData())) {
    event->ignore();  // a file: the window's
    return;
  }
  Hover(drawing_.Under(mapToScene(event->position().toPoint())));
  event->acceptProposedAction();
}

void CanvasView::dragLeaveEvent(QDragLeaveEvent* /*event*/) {
  Hover(std::monostate{});
}

void CanvasView::dropEvent(QDropEvent* event) {
  const auto dragged = qtui::DraggedIn(*event->mimeData());
  Hover(std::monostate{});
  if (!dragged) {
    event->ignore();
    return;
  }
  event->acceptProposedAction();
  const QPointF at = mapToScene(event->position().toPoint());
  emit Dropped(*dragged, drawing_.Under(at), at);
}

// ---- asked about

void CanvasView::contextMenuEvent(QContextMenuEvent* event) {
  const Selection under = drawing_.Under(mapToScene(event->pos()));
  const auto* id = std::get_if<std::string>(&under);
  // On one of several it is about all of them.
  if (!id || !BoxesIn(selection_).contains(*id)) Choose(under);
  emit MenuWanted(event->globalPos());
}

bool CanvasView::viewportEvent(QEvent* event) {
  if (event->type() == QEvent::ToolTip) {
    const auto* help = static_cast<QHelpEvent*>(event);
    const std::string tip = drawing_.TipAt(mapToScene(help->pos()));
    if (tip.empty()) {
      QToolTip::hideText();
    } else {
      QToolTip::showText(help->globalPos(), QString::fromStdString(tip),
                         viewport());
    }
    return true;
  }
  return QGraphicsView::viewportEvent(event);
}

void CanvasView::keyPressEvent(QKeyEvent* event) {
  if (event->key() == Qt::Key_Escape) {
    if (!StopDrag()) Choose(std::monostate{});
    if (!held()) TellLetGo();
    return;
  }
  const bool erase =
      event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace;
  if (erase && !std::holds_alternative<std::monostate>(selection_)) {
    emit DeleteWanted(selection_);
    return;
  }
  QGraphicsView::keyPressEvent(event);
}

// ---- while it runs

void CanvasView::Flow(bool on) {
  if (on == flowing_) return;
  flowing_ = on;
  if (on) moves_ = qtui::MayMove();
  drawing_.Flow(on);
  RunTimer();
}

void CanvasView::RunTimer() {
  if (flowing_ && moves_ && isVisible()) {
    flow_timer_.start();
  } else {
    flow_timer_.stop();
  }
}

void CanvasView::Pass() {
  if (window()->isMinimized() || visibleRegion().isEmpty()) return;
  QRegion region;
  const QRect seen = viewport()->rect();
  for (const QRectF& piece : drawing_.Pass()) {
    region += mapFromScene(piece).boundingRect().intersected(seen);
  }
  viewport()->update(region);
}

void CanvasView::showEvent(QShowEvent* event) {
  QGraphicsView::showEvent(event);
  RunTimer();
}

void CanvasView::hideEvent(QHideEvent* event) {
  QGraphicsView::hideEvent(event);
  RunTimer();
}

// ---- how it looks

void CanvasView::changeEvent(QEvent* event) {
  QGraphicsView::changeEvent(event);
  if (!qtui::IsSchemeChange(*event)) return;
  resetCachedContent();
  drawing_.Redraw();
}

void CanvasView::drawBackground(QPainter* painter, const QRectF& rect) {
  const qtui::Colors& c = qtui::Current();
  painter->fillRect(rect, c.background);
  if (ZoomLevel() < kNoGrid) return;
  QPolygonF dots;
  for (double x = std::floor(rect.left() / kGrid) * kGrid; x < rect.right();
       x += kGrid) {
    for (double y = std::floor(rect.top() / kGrid) * kGrid; y < rect.bottom();
         y += kGrid) {
      dots << QPointF(x, y);
    }
  }
  QPen pen(c.grid, 2);
  pen.setCosmetic(true);
  pen.setCapStyle(Qt::RoundCap);
  painter->setPen(pen);
  painter->drawPoints(dots);
}

}  // namespace gps::ui
