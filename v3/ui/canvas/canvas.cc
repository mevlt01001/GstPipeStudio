// canvas.cc – see canvas.h. A box: its name and what it is on top, then one
// row per pad, sinks on the left, srcs on the right; a Request template is
// "+ sink_%u". A link is a curve from a src dot to a sink dot.
// SPDX-License-Identifier: MIT
#include "ui/canvas/canvas.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <QApplication>
#include <QBrush>
#include <QColor>
#include <QContextMenuEvent>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFont>
#include <QFontMetricsF>
#include <QFrame>
#include <QGraphicsEllipseItem>
#include <QGraphicsPathItem>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QGraphicsSimpleTextItem>
#include <QGraphicsView>
#include <QHBoxLayout>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QPen>
#include <QPoint>
#include <QPointF>
#include <QPolygonF>
#include <QRect>
#include <QRectF>
#include <QResizeEvent>
#include <QScrollBar>
#include <QString>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QTransform>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QWidget>
#include <Qt>

#include "doc/diagram/diagram.h"
#include "layoutengine/layoutengine.h"
#include "model/catalog/catalog.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"
#include "nvidia/badge/badge.h"
#include "qtui/dragged.h"
#include "qtui/theme.h"

namespace gps::ui {
namespace {

constexpr double kHeader = 40;    // the name and what it is
constexpr double kRow = 20;       // a pad
constexpr double kInset = 10;     // text from the box's edge
constexpr double kDot = 4;        // a pad dot's radius
constexpr double kHit = 7;        // how near a dot a press takes it
constexpr double kLinkHit = 10;   // how wide a link is to the mouse
constexpr double kNoteLine = 16;  // a line under a box
constexpr double kNoteGap = 4;    // between a box and its lines
constexpr double kWords = 3;      // a link's words lie over the links
constexpr double kOut = 14;       // a link's way out of a box, round it
constexpr double kNext = 7;       // the "+" beside a free src pad, its radius
constexpr double kNextAway = 14;  // its middle, from the dot
constexpr double kMark = 3;       // NVIDIA's mark's radius
constexpr int kBeginWidth = 420;  // the empty canvas's words
constexpr double kGrid = 16;      // between the canvas's dots
constexpr double kFlowStep = 1;   // a flowing link's dashes, each tick
constexpr int kFlowMs = 40;
constexpr double kSnap =
    6;  // how near another box's edge a dragged one's jumps
constexpr double kZoomStep = 1.15;  // a wheel's notch, a button's press
constexpr double kMinZoom = 0.25;
constexpr double kMaxZoom = 3;

// A link takes a press near its curve, not inside its hull.
class LinkItem : public QGraphicsPathItem {
 public:
  using QGraphicsPathItem::QGraphicsPathItem;
  QPainterPath shape() const override {
    QPainterPathStroker stroker;
    stroker.setWidth(kLinkHit);
    return stroker.createStroke(path());
  }
};

// Where a link back to a box behind crosses: between the two, or below both
// when they stand side by side.
double Lane(const QRectF& a, const QRectF& b) {
  if (a.bottom() < b.top()) return (a.bottom() + b.top()) / 2;
  if (b.bottom() < a.top()) return (b.bottom() + a.top()) / 2;
  return std::max(a.bottom(), b.bottom()) + kOut;
}

// A link's way: across, down or up, across; a sink behind its src is gone
// round on the lane, out of both boxes.
QPainterPath Square(QPointF from, QPointF to, double lane) {
  QPainterPath path(from);
  if (to.x() - from.x() >= 2 * kOut) {
    const double middle = (from.x() + to.x()) / 2;
    path.lineTo(middle, from.y());
    path.lineTo(middle, to.y());
  } else {
    path.lineTo(from.x() + kOut, from.y());
    path.lineTo(from.x() + kOut, lane);
    path.lineTo(to.x() - kOut, lane);
    path.lineTo(to.x() - kOut, to.y());
  }
  path.lineTo(to);
  return path;
}

// Whether a box gets NVIDIA's mark: nvidia.badge's rule on its factory.
bool Nvidia(const model::Graph& graph, const std::string& id) {
  const model::Graph::Element* e = graph.Find(id);
  return e && nvidia::Badge("", e->factory);
}

QString Q(const std::string& text) { return QString::fromStdString(text); }

std::string Label(const model::PadTemplateInfo& pad) {
  return pad.presence == model::PadPresence::kRequest ? "+ " + pad.name
                                                      : pad.name;
}

// What the box is: an element's factory, a reference's template.
std::string What(const model::Graph& graph, const std::string& id) {
  if (const model::Graph::Element* e = graph.Find(id)) return e->factory;
  for (const model::Graph::Template& t : graph.templates()) {
    const std::string* name = t.Get("template");
    if (t.id == id && name) return "template " + *name;
  }
  return "";
}

struct BeginButtons {
  QToolButton* picture;
  QToolButton* own;
};

// What the empty canvas says.
BeginButtons FillBegin(QWidget& page) {
  page.setObjectName("Begin");
  auto* layout = new QVBoxLayout(&page);
  layout->setSpacing(8);
  auto* title = new QLabel("An empty pipeline");
  QFont font = qtui::UiFont(13);
  font.setBold(true);
  title->setFont(font);
  auto* how = new QLabel(
      "A pipeline begins with a source, passes its pictures or sound from "
      "element to element, and ends in a sink that shows or saves them.\n\n"
      "Drag an element here from the list on the left, or double-click it "
      "there. Then click the + beside it to choose what comes next.");
  how->setObjectName("Hint");
  how->setWordWrap(true);
  auto* button = new QToolButton;
  button->setObjectName("Primary");
  button->setText("Start with a test picture");
  button->setToolTip(
      "A moving picture and a window that shows it, to go on "
      "from");
  button->setCursor(Qt::PointingHandCursor);
  for (QLabel* l : {title, how}) l->setAlignment(Qt::AlignCenter);
  layout->addWidget(title);
  layout->addWidget(how);
  layout->addSpacing(6);
  layout->addWidget(button, 0, Qt::AlignCenter);
  auto* own = new QToolButton;
  own->setObjectName("LinkButton");
  own->setText("Make an effect of your own…");
  own->setToolTip(
      "An element made of blocks: no code needed, and tried on a test picture");
  own->setCursor(Qt::PointingHandCursor);
  layout->addWidget(own, 0, Qt::AlignCenter);
  return {button, own};
}

QGraphicsSimpleTextItem* Text(QGraphicsScene& scene, const std::string& text,
                              const QFont& font, const QColor& color,
                              QPointF at) {
  QGraphicsSimpleTextItem* item = scene.addSimpleText(Q(text), font);
  item->setBrush(color);
  item->setPos(at);
  return item;
}

}  // namespace

CanvasView::CanvasView(QWidget* parent)
    : QGraphicsView(parent),
      zoom_bar_(new QWidget(this)),
      zoom_label_(new QLabel),
      begin_(new QWidget(this)) {
  setScene(&scene_);
  setRenderHint(QPainter::Antialiasing);
  setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
  setFocusPolicy(Qt::StrongFocus);
  setFrameShape(QFrame::NoFrame);
  connect(&flow_timer_, &QTimer::timeout, this, [this] {
    flow_ += kFlowStep;
    Paint();
  });
  // The zoom, over the canvas's corner.
  zoom_bar_->setObjectName("ZoomBar");
  zoom_bar_->setAttribute(Qt::WA_StyledBackground);
  auto* bar = new QHBoxLayout(zoom_bar_);
  bar->setContentsMargins(3, 3, 3, 3);
  bar->setSpacing(2);
  const auto button = [this, bar](const char* text, const char* tip,
                                  auto what) {
    auto* b = new QToolButton;
    b->setText(text);
    b->setToolTip(tip);
    b->setFocusPolicy(Qt::NoFocus);
    connect(b, &QToolButton::clicked, this, what);
    bar->addWidget(b);
  };
  button("−", "Zoom out", [this] { ZoomBy(-1); });
  zoom_label_->setMinimumWidth(40);
  zoom_label_->setAlignment(Qt::AlignCenter);
  bar->addWidget(zoom_label_);
  button("+", "Zoom in", [this] { ZoomBy(+1); });
  button("⤢", "Fit the pipeline", [this] { Fit(); });
  const BeginButtons begin = FillBegin(*begin_);
  connect(begin.picture, &QToolButton::clicked, this,
          [this] { emit BeginWanted(); });
  connect(begin.own, &QToolButton::clicked, this, [this] { emit OwnWanted(); });
  setAcceptDrops(true);
  placer_ = [](const model::Graph& graph,
               const std::map<std::string, doc::BoxSize>& sizes) {
    return Layout{doc::Placement(graph, sizes), false};
  };
  Zoom(1);
}

CanvasView::~CanvasView() = default;

Boxes BoxesIn(const Selection& selection) {
  if (const auto* id = std::get_if<std::string>(&selection)) return {*id};
  const auto* several = std::get_if<Boxes>(&selection);
  return several ? *several : Boxes{};
}

Selection Of(const Boxes& boxes) {
  if (boxes.empty()) return std::monostate{};
  if (boxes.size() == 1) return *boxes.begin();
  return boxes;
}

void CanvasView::ShowNotes(const Notes& notes, const std::string& help) {
  notes_ = notes;
  notes_help_ = help;
  Redraw();
}

void CanvasView::ShowLinkNotes(const LinkNotes& notes) {
  link_notes_ = notes;
  Redraw();
}

// Above a straight link, over the upright part of another.
void CanvasView::DrawLinkNotes() {
  const qtui::Colors& c = qtui::Current();
  const QFont font = qtui::UiFont(8);
  const QFontMetricsF metrics(font);
  std::vector<QRectF> taken;
  for (const Box& b : boxes_) taken.push_back(b.rect.united(b.notes));
  for (const Link& l : links_) {
    const auto it = link_notes_.find(l.src);
    if (it == link_notes_.end() || it->second.lines.empty()) continue;
    double width = 0;
    for (const std::string& line : it->second.lines) {
      width = std::max(width, metrics.horizontalAdvance(Q(line)));
    }
    const double high =
        metrics.height() * static_cast<double>(it->second.lines.size());
    const QRectF way = l.item->path().boundingRect();
    QRectF pill(0, 0, width + 2 * kNoteGap, high + kNoteGap);
    pill.moveCenter(way.center());
    if (way.height() < pill.height()) pill.moveBottom(way.top() - kNoteGap);
    if (std::ranges::any_of(
            taken, [&](const QRectF& r) { return r.intersects(pill); })) {
      continue;
    }
    taken.push_back(pill);
    QPainterPath round;
    round.addRoundedRect(pill, 4, 4);
    scene_.addPath(round, QPen(c.line), QBrush(c.background))
        ->setZValue(kWords);
    double y = pill.top() + kNoteGap / 2;
    for (const std::string& line : it->second.lines) {
      Text(scene_, line, font, c.muted, QPointF(pill.left() + kNoteGap, y))
          ->setZValue(kWords);
      y += metrics.height();
    }
  }
}

void CanvasView::Redraw() {
  const model::Graph graph = graph_;
  const Pads pads = pads_;
  Show(graph, pads);
}

void CanvasView::changeEvent(QEvent* event) {
  QGraphicsView::changeEvent(event);
  if (!qtui::IsSchemeChange(*event)) return;
  ShowNotes(notes_, notes_help_);  // the scheme changed: drawn in its colours
}

void CanvasView::Show(const model::Graph& graph, const Pads& pads) {
  graph_ = graph;
  pads_ = pads;
  drag_.reset();
  if (marquee_) marquee_->item = nullptr;  // drawn again as it moves on
  over_ = std::monostate{};
  scene_.clear();
  boxes_.clear();
  links_.clear();

  // The boxes and their pads (doc.diagram's rule).
  std::vector<std::string> ids;
  std::map<std::string, std::vector<model::PadTemplateInfo>> rows;
  for (doc::DiagramBox& b : doc::BoxesOf(graph, pads)) {
    ids.push_back(b.id);
    rows[b.id] = std::move(b.pads);
  }

  // Their sizes, then where they go.
  const QFont font = qtui::UiFont();
  QFont bold = font;
  bold.setBold(true);
  const QFontMetricsF plain_metrics(font);
  const QFontMetricsF bold_metrics(bold);
  std::vector<layoutengine::Box> measured;
  for (const std::string& id : ids) {
    double sinks = 0;
    double srcs = 0;
    int sink_rows = 0;
    int src_rows = 0;
    for (const auto& p : rows[id]) {
      const double w = plain_metrics.horizontalAdvance(Q(Label(p)));
      if (p.is_src) {
        srcs = std::max(srcs, w);
        ++src_rows;
      } else {
        sinks = std::max(sinks, w);
        ++sink_rows;
      }
    }
    const double mark = Nvidia(graph, id) ? 3 * kMark + 2 : 0;
    double width =
        std::max({bold_metrics.horizontalAdvance(Q(id)) + mark,
                  plain_metrics.horizontalAdvance(Q(What(graph, id))),
                  sinks + srcs + 3 * kInset}) +
        2 * kInset;
    double notes = 0;  // under the box, placed with it
    if (const auto it = notes_.find(id); it != notes_.end()) {
      for (const std::string& line : it->second) {
        width = std::max(width,
                         plain_metrics.horizontalAdvance(Q(line)) + 2 * kInset);
      }
      notes = kNoteGap + kNoteLine * static_cast<double>(it->second.size()) +
              kNoteGap;
    }
    measured.push_back(
        {id, width,
         kHeader + kRow * std::max({sink_rows, src_rows, 1}) + notes});
  }
  std::map<std::string, doc::BoxSize> sizes;
  for (const layoutengine::Box& m : measured) sizes[m.id] = {m.width, m.height};
  const Layout layout = placer_(graph, sizes);

  const qtui::Colors& c = qtui::Current();
  for (const layoutengine::Box& m : measured) {
    layoutengine::Placed at = layout.places.at(m.id);
    if (move_ && move_->boxes.contains(m.id)) {
      at.x += move_->by.x();
      at.y += move_->by.y();
    }
    const auto notes = notes_.find(m.id);
    const double note_height =
        notes == notes_.end()
            ? 0
            : kNoteGap + kNoteLine * static_cast<double>(notes->second.size()) +
                  kNoteGap;
    Box box{
        m.id, QRectF(at.x, at.y, m.width, m.height - note_height), {}, nullptr};
    if (notes != notes_.end()) {
      const QRectF under(box.rect.left(), box.rect.bottom() + kNoteGap,
                         box.rect.width(), note_height - kNoteGap);
      QPainterPath round;
      round.addRoundedRect(under, 4, 4);
      scene_.addPath(round, Qt::NoPen, QBrush(c.box));
      box.notes = under;
      double y = under.top() + kNoteGap / 2;
      for (const std::string& line : notes->second) {
        Text(scene_, line, font,
             line == notes->second.front() ? c.text : c.muted,
             QPointF(under.left() + kInset, y));
        y += kNoteLine;
      }
    }
    QPainterPath outline;
    outline.addRoundedRect(box.rect, 8, 8);
    box.frame = scene_.addPath(outline, QPen(c.line), QBrush(c.panel));
    const QPainterPath head = outline.intersected(  // round on top only
        [&] {
          QPainterPath top;
          top.addRect(
              QRectF(box.rect.topLeft(), QSizeF(box.rect.width(), kHeader)));
          return top;
        }());
    const bool reference = graph.Find(m.id) == nullptr;
    scene_.addPath(head, Qt::NoPen,
                   QBrush(reference ? c.template_header : c.element_header));
    Text(scene_, m.id, bold, c.text, box.rect.topLeft() + QPointF(kInset, 4));
    if (Nvidia(graph, m.id)) {
      const QPointF at =
          box.rect.topLeft() +
          QPointF(kInset + bold_metrics.horizontalAdvance(Q(m.id)) + 2 * kMark,
                  4 + bold_metrics.height() / 2);
      scene_
          .addEllipse(
              QRectF(at - QPointF(kMark, kMark), QSizeF(2 * kMark, 2 * kMark)),
              Qt::NoPen, QBrush(c.nvidia))
          ->setToolTip("NVIDIA");
    }
    scene_.addLine(box.rect.left(), box.rect.top() + kHeader, box.rect.right(),
                   box.rect.top() + kHeader, QPen(c.line));
    Text(scene_, What(graph, m.id), font, c.muted,
         box.rect.topLeft() + QPointF(kInset, 21));
    int sink_row = 0;
    int src_row = 0;
    for (const auto& p : rows[m.id]) {
      const int row = p.is_src ? src_row++ : sink_row++;
      const double y = box.rect.top() + kHeader + kRow * row + kRow / 2;
      const QPointF dot(p.is_src ? box.rect.right() : box.rect.left(), y);
      const bool next =
          p.is_src && std::none_of(graph.links().begin(), graph.links().end(),
                                   [&](const auto& l) {
                                     return l.src.element == m.id &&
                                            l.src.template_name == p.name;
                                   });
      box.rows.push_back({p.name, p.is_src, dot, next});
      if (next) {
        const QPointF at = dot + QPointF(kNextAway, 0);
        scene_.addEllipse(
            QRectF(at - QPointF(kNext, kNext), QSizeF(2 * kNext, 2 * kNext)),
            QPen(c.accent), QBrush(c.accent_soft));
        const double arm = kNext / 2;
        scene_.addLine(at.x() - arm, at.y(), at.x() + arm, at.y(),
                       QPen(c.text, 1.5));
        scene_.addLine(at.x(), at.y() - arm, at.x(), at.y() + arm,
                       QPen(c.text, 1.5));
      }
      scene_.addEllipse(
          QRectF(dot - QPointF(kDot, kDot), QSizeF(2 * kDot, 2 * kDot)),
          Qt::NoPen, QBrush(p.is_src ? c.accent : c.line_strong));
      const QString label = Q(Label(p));
      const double x = p.is_src ? box.rect.right() - kInset -
                                      plain_metrics.horizontalAdvance(label)
                                : box.rect.left() + kInset;
      Text(scene_, Label(p), font, c.text,
           QPointF(x, y - plain_metrics.height() / 2));
    }
    boxes_.push_back(std::move(box));
  }

  for (const auto& l : graph.links()) {
    const Box* from = FindBox(l.src.element);
    const Box* to = FindBox(l.sink.element);
    if (!from || !to) continue;
    std::optional<QPointF> a;
    std::optional<QPointF> b;
    for (const Row& r : from->rows) {
      if (r.is_src && r.pad == l.src.template_name) a = r.dot;
    }
    for (const Row& r : to->rows) {
      if (!r.is_src && r.pad == l.sink.name) b = r.dot;
    }
    if (!a || !b) continue;
    auto* item = new LinkItem(Square(*a, *b, Lane(from->rect, to->rect)));
    scene_.addItem(item);  // the scene owns it
    links_.push_back({l.src, item});
  }
  DrawLinkNotes();
  begin_->setVisible(boxes_.empty());
  PlaceOverlays();
  if (!move_) Bound(layout.by_hand);

  Boxes there = BoxesIn(selection_);
  const std::size_t were = there.size();
  std::erase_if(there, [&](const std::string& id) { return !FindBox(id); });
  const bool gone =
      there.size() != were ||
      (std::holds_alternative<model::SrcPadKey>(selection_) &&
       std::none_of(links_.begin(), links_.end(), [&](const Link& l) {
         return l.src == std::get<model::SrcPadKey>(selection_);
       }));
  if (gone) {
    selection_ = Of(there);
    emit Selected(selection_);
  }
  Paint();
}

void CanvasView::Bound(bool by_hand) {
  QRectF all = scene_.itemsBoundingRect().adjusted(-40, -40, 40, 40);
  const QPointF corner = mapToScene(QPoint(0, 0));
  if (by_hand) {  // what is seen stays in it, or the view would jump
    all |= mapToScene(viewport()->rect()).boundingRect();
  }
  scene_.setSceneRect(all);
  if (!by_hand) return;
  const QPoint off = mapFromScene(corner);
  horizontalScrollBar()->setValue(horizontalScrollBar()->value() + off.x());
  verticalScrollBar()->setValue(verticalScrollBar()->value() + off.y());
}

void CanvasView::SelectAll() {
  Boxes all;
  for (const Box& b : boxes_) all.insert(b.id);
  Choose(Of(all));
}

void CanvasView::Select(const Selection& selection) {
  selection_ = selection;
  Paint();
  if (const auto at = Where(selection)) {
    ensureVisible(QRectF(mapToScene(*at), QSizeF(1, 1)));
  }
}

std::optional<QPoint> CanvasView::PadPoint(const std::string& box,
                                           const std::string& pad) const {
  const Box* b = FindBox(box);
  if (!b) return std::nullopt;
  for (const Row& r : b->rows) {
    if (r.pad == pad) return mapFromScene(r.dot);
  }
  return std::nullopt;
}

std::optional<QPoint> CanvasView::Where(const Selection& selection) const {
  if (const Boxes boxes = BoxesIn(selection); !boxes.empty()) {
    const Box* b = FindBox(*boxes.begin());
    if (b) {
      return mapFromScene(b->rect.topLeft() +
                          QPointF(b->rect.width() / 2, kHeader / 2));
    }
  }
  if (const auto* key = std::get_if<model::SrcPadKey>(&selection)) {
    for (const Link& l : links_) {
      if (l.src == *key) {
        return mapFromScene(l.item->path().pointAtPercent(0.5));
      }
    }
  }
  return std::nullopt;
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
  const QPointF at = mapToScene(event->position().toPoint());
  const bool more =
      event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier);
  const Box* box = nullptr;
  if (const Row* row = PadAt(at, &box); row && row->is_src) {
    drag_ = Drag{box->id, row->pad, row->dot, nullptr};
    drag_->line = scene_.addPath(Square(row->dot, at, at.y()),
                                 QPen(qtui::Current().accent, 2, Qt::DashLine));
    return;
  }
  if (const Box* hit = BoxAt(at)) {
    const std::string id = hit->id;
    const QPointF corner = hit->rect.topLeft();
    Boxes boxes = BoxesIn(selection_);
    if (more) {  // one more, or one less
      if (boxes.erase(id) == 0) boxes.insert(id);
      Choose(Of(boxes));
      return;
    }
    if (!boxes.contains(id)) boxes = {id};
    Choose(Of(boxes));
    move_ = Move{id, boxes, at, corner, {}};
    return;
  }
  if (const Link* link = LinkAt(at)) {
    Choose(link->src);
    return;
  }
  marquee_ = Marquee{at, more ? BoxesIn(selection_) : Boxes{}, nullptr};
  if (!more) Choose(std::monostate{});
}

void CanvasView::mouseMoveEvent(QMouseEvent* event) {
  const QPoint here = event->position().toPoint();
  const QPointF at = mapToScene(here);
  if (pan_) {
    const QPoint by = here - *pan_;
    pan_ = here;
    horizontalScrollBar()->setValue(horizontalScrollBar()->value() - by.x());
    verticalScrollBar()->setValue(verticalScrollBar()->value() - by.y());
  } else if (move_) {
    if (!move_->on && (here - mapFromScene(move_->from)).manhattanLength() <
                          QApplication::startDragDistance()) {
      return;
    }
    move_->on = true;
    MoveTo(at);
  } else if (marquee_) {
    MarkTo(at);
  } else if (drag_) {
    drag_->line->setPath(Square(drag_->from, at, at.y()));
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
  for (const Box& b : boxes_) {
    if (move_->boxes.contains(b.id)) continue;
    const QPointF away = b.rect.topLeft() - wanted;
    if (std::abs(away.x()) < nearest_x) {
      nearest_x = std::abs(away.x());
      corner.setX(b.rect.left());
    }
    if (std::abs(away.y()) < nearest_y) {
      nearest_y = std::abs(away.y());
      corner.setY(b.rect.top());
    }
  }
  move_->by = corner - move_->corner;
  Redraw();
}

void CanvasView::MarkTo(QPointF at) {
  const QRectF area = QRectF(marquee_->from, at).normalized();
  if (!marquee_->item) {
    QColor fill = qtui::Current().accent;
    fill.setAlpha(30);
    marquee_->item = scene_.addRect(
        area, QPen(qtui::Current().accent, 1, Qt::DashLine), QBrush(fill));
    marquee_->item->setZValue(3);
  }
  marquee_->item->setRect(area);
  Boxes boxes = marquee_->with;
  for (const Box& b : boxes_) {
    if (b.rect.intersects(area)) boxes.insert(b.id);
  }
  Choose(Of(boxes));
}

bool CanvasView::StopDrag() {
  const bool dragged = drag_ || (move_ && move_->on) || marquee_;
  if (drag_) {
    delete drag_->line;  // which takes it from the scene
    drag_.reset();
  }
  if (marquee_) {
    delete marquee_->item;
    marquee_.reset();
  }
  if (move_) {
    const bool on = move_->on;
    move_.reset();
    if (on) Redraw();
  }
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
  if (move_) {
    const Move move = *move_;
    move_.reset();
    if (move.on) {
      emit Moved(move.boxes, move.by.x(), move.by.y());
      Redraw();
    } else {
      Choose(move.grabbed);  // a click: of several, this one
    }
    return;
  }
  if (!drag_) {
    StopDrag();
    return;
  }
  const Drag drag = *drag_;
  StopDrag();
  const QPointF at = mapToScene(event->position().toPoint());
  const Box* box = nullptr;
  if (const Row* row = PadAt(at, &box); row && !row->is_src) {
    emit LinkWanted(drag.box, drag.pad, box->id, row->pad);
  } else if (row && box->id == drag.box && row->pad == drag.pad) {
    emit FollowWanted(drag.box, drag.pad);  // a click
  } else if (const Box* hit = BoxAt(at)) {
    if (hit->id != drag.box) emit LinkWanted(drag.box, drag.pad, hit->id, "");
  } else {
    emit FollowWanted(drag.box, drag.pad);
  }
}

// ---- from the lists

void CanvasView::dragEnterEvent(QDragEnterEvent* event) {
  if (qtui::DraggedIn(*event->mimeData())) event->acceptProposedAction();
}

void CanvasView::dragMoveEvent(QDragMoveEvent* event) {
  if (!qtui::DraggedIn(*event->mimeData())) return;
  Hover(Under(mapToScene(event->position().toPoint())));
  event->acceptProposedAction();
}

void CanvasView::dragLeaveEvent(QDragLeaveEvent* /*event*/) {
  Hover(std::monostate{});
}

void CanvasView::dropEvent(QDropEvent* event) {
  const auto dragged = qtui::DraggedIn(*event->mimeData());
  Hover(std::monostate{});
  if (!dragged) return;
  event->acceptProposedAction();
  const QPointF at = mapToScene(event->position().toPoint());
  emit Dropped(*dragged, Under(at), at);
}

void CanvasView::Hover(const Selection& over) {
  if (over == over_) return;
  over_ = over;
  Paint();
}

// ---- asked about

void CanvasView::contextMenuEvent(QContextMenuEvent* event) {
  const Selection under = Under(mapToScene(event->pos()));
  const auto* id = std::get_if<std::string>(&under);
  // On one of several it is about all of them.
  if (!id || !BoxesIn(selection_).contains(*id)) Choose(under);
  emit MenuWanted(event->globalPos());
}

bool CanvasView::viewportEvent(QEvent* event) {
  if (event->type() == QEvent::ToolTip) {
    const auto* help = static_cast<QHelpEvent*>(event);
    const QString tip = TipAt(mapToScene(help->pos()));
    if (tip.isEmpty()) {
      QToolTip::hideText();
    } else {
      QToolTip::showText(help->globalPos(), tip, viewport());
    }
    return true;
  }
  return QGraphicsView::viewportEvent(event);
}

QString CanvasView::TipAt(QPointF point) const {
  const Box* box = nullptr;
  if (const Row* row = PadAt(point, &box)) {
    return row->is_src
               ? Q("<b>" + row->pad + "</b>: what " + box->id +
                   " gives out.<br>Click it to choose what comes next, or "
                   "drag it to another element.")
               : Q("<b>" + row->pad + "</b>: what " + box->id +
                   " takes in.<br>Drag another element's output here.");
  }
  for (const Box& b : boxes_) {
    if (b.notes.contains(point)) return Q(notes_help_);
  }
  if (const Link* link = LinkAt(point)) {
    const auto it = link_notes_.find(link->src);
    if (it != link_notes_.end()) return Q(it->second.help);
  }
  return "";
}

void CanvasView::mouseDoubleClickEvent(QMouseEvent* event) {
  const QPointF at = mapToScene(event->position().toPoint());
  if (const Box* hit = BoxAt(at); hit && event->button() == Qt::LeftButton) {
    emit OpenWanted(hit->id);
    return;
  }
  QGraphicsView::mouseDoubleClickEvent(event);
}

void CanvasView::keyPressEvent(QKeyEvent* event) {
  if (event->key() == Qt::Key_Escape) {
    if (!StopDrag()) Choose(std::monostate{});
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

void CanvasView::wheelEvent(QWheelEvent* event) {
  if (!(event->modifiers() & Qt::ControlModifier)) {
    QGraphicsView::wheelEvent(event);
    return;
  }
  ZoomBy(event->angleDelta().y() / 120.0);
}

const CanvasView::Box* CanvasView::BoxAt(QPointF point) const {
  for (const Box& b : boxes_) {
    if (b.rect.contains(point)) return &b;
  }
  return nullptr;
}

const CanvasView::Row* CanvasView::PadAt(QPointF point, const Box** box) const {
  for (const Box& b : boxes_) {
    for (const Row& r : b.rows) {
      const double right = r.next ? kNextAway + kNext : kHit;  // the "+" too
      if (QRectF(r.dot - QPointF(kHit, kHit), r.dot + QPointF(right, kHit))
              .contains(point)) {
        *box = &b;
        return &r;
      }
    }
  }
  return nullptr;
}

const CanvasView::Link* CanvasView::LinkAt(QPointF point) const {
  for (const Link& l : links_) {
    if (l.item->shape().contains(point)) return &l;
  }
  return nullptr;
}

Selection CanvasView::Under(QPointF point) const {
  if (const Box* box = BoxAt(point)) return box->id;
  if (const Link* link = LinkAt(point)) return link->src;
  return std::monostate{};
}

const CanvasView::Box* CanvasView::FindBox(const std::string& id) const {
  for (const Box& b : boxes_) {
    if (b.id == id) return &b;
  }
  return nullptr;
}

void CanvasView::Choose(const Selection& selection) {
  if (selection == selection_) return;
  selection_ = selection;
  Paint();
  emit Selected(selection_);
}

void CanvasView::Paint() {
  const qtui::Colors& c = qtui::Current();
  const Boxes boxes = BoxesIn(selection_);
  for (const Box& b : boxes_) {
    const bool chosen = boxes.contains(b.id) || over_ == Selection(b.id);
    b.frame->setPen(chosen ? QPen(c.accent, 2) : QPen(c.line, 1));
  }
  const auto* key = std::get_if<model::SrcPadKey>(&selection_);
  for (const Link& l : links_) {
    const bool chosen = (key && *key == l.src) || over_ == Selection(l.src);
    QPen pen(chosen ? c.accent : flowing_ ? c.live : c.link, chosen ? 3 : 2);
    pen.setJoinStyle(Qt::RoundJoin);
    if (flowing_) {
      pen.setDashPattern({4, 3});
      pen.setDashOffset(-flow_);
    }
    l.item->setPen(pen);
    l.item->setZValue(chosen ? 2 : 1);
  }
}

void CanvasView::Flow(bool on) {
  if (on == flowing_) return;
  flowing_ = on;
  flow_ = 0;
  if (on) {
    flow_timer_.start(kFlowMs);
  } else {
    flow_timer_.stop();
  }
  Paint();
}

void CanvasView::ZoomBy(double steps) {
  Zoom(ZoomLevel() * std::pow(kZoomStep, steps));
}

void CanvasView::Zoom(double factor) {
  const double z = std::clamp(factor, kMinZoom, kMaxZoom);
  setTransform(QTransform::fromScale(z, z));
  zoom_label_->setText(QString("%1%").arg(std::lround(z * 100)));
}

double CanvasView::ZoomLevel() const { return transform().m11(); }

void CanvasView::Fit() {
  if (boxes_.empty()) {
    Zoom(1);
    return;
  }
  fitInView(scene_.itemsBoundingRect().adjusted(-24, -24, 24, 24),
            Qt::KeepAspectRatio);
  Zoom(std::min(ZoomLevel(), 1.0));  // never larger than life
}

void CanvasView::drawBackground(QPainter* painter, const QRectF& rect) {
  const qtui::Colors& c = qtui::Current();
  painter->fillRect(rect, c.background);
  if (ZoomLevel() < 0.5) return;  // dots too close: none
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

void CanvasView::resizeEvent(QResizeEvent* event) {
  QGraphicsView::resizeEvent(event);
  PlaceOverlays();
}

void CanvasView::PlaceOverlays() {
  zoom_bar_->adjustSize();
  const QRect view = viewport()->geometry();
  zoom_bar_->move(view.right() - zoom_bar_->width() - 12,
                  view.bottom() - zoom_bar_->height() - 12);
  begin_->resize(kBeginWidth, begin_->layout()->heightForWidth(kBeginWidth));
  begin_->move(view.center() - begin_->rect().center());
}

}  // namespace gps::ui
