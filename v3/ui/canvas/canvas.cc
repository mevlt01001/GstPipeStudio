// canvas.cc – see canvas.h. A box: its name and what it is on top, then one
// row per pad, sinks on the left, srcs on the right; a Request template is
// "+ sink_%u". A link is a curve from a src dot to a sink dot.
// SPDX-License-Identifier: MIT
#include "ui/canvas/canvas.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <QBrush>
#include <QColor>
#include <QFont>
#include <QFontMetricsF>
#include <QGraphicsEllipseItem>
#include <QGraphicsPathItem>
#include <QGraphicsScene>
#include <QGraphicsSimpleTextItem>
#include <QGraphicsView>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QPen>
#include <QPoint>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QWheelEvent>
#include <QWidget>
#include <Qt>

#include "layoutengine/layoutengine.h"
#include "model/catalog/catalog.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"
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

QPainterPath Curve(QPointF from, QPointF to) {
  const double dx = std::max(40.0, std::abs(to.x() - from.x()) / 2);
  QPainterPath path(from);
  path.cubicTo(from + QPointF(dx, 0), to - QPointF(dx, 0), to);
  return path;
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

QGraphicsSimpleTextItem* Text(QGraphicsScene& scene, const std::string& text,
                              const QFont& font, const QColor& color,
                              QPointF at) {
  QGraphicsSimpleTextItem* item = scene.addSimpleText(Q(text), font);
  item->setBrush(color);
  item->setPos(at);
  return item;
}

}  // namespace

CanvasView::CanvasView(QWidget* parent) : QGraphicsView(parent) {
  setScene(&scene_);
  setRenderHint(QPainter::Antialiasing);
  setBackgroundBrush(qtui::Dark().background);
  setDragMode(QGraphicsView::ScrollHandDrag);
  setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
  setFocusPolicy(Qt::StrongFocus);
}

CanvasView::~CanvasView() = default;

void CanvasView::ShowNotes(const Notes& notes) {
  notes_ = notes;
  const model::Graph graph = graph_;
  const Pads pads = pads_;
  Show(graph, pads);
}

void CanvasView::Show(const model::Graph& graph, const Pads& pads) {
  graph_ = graph;
  pads_ = pads;
  drag_.reset();
  scene_.clear();
  boxes_.clear();
  links_.clear();

  // The boxes and their pads; a pad only a link names is added.
  std::vector<std::string> ids;
  for (const auto& e : graph.elements()) ids.push_back(e.name);
  for (const auto& t : graph.templates()) {
    if (graph.IsReference(t)) ids.push_back(t.id);
  }
  std::map<std::string, std::vector<model::PadTemplateInfo>> rows;
  for (const std::string& id : ids) {
    const auto it = pads.find(id);
    rows[id] =
        it == pads.end() ? std::vector<model::PadTemplateInfo>{} : it->second;
  }
  auto ensure = [&](const std::string& box, const std::string& pad,
                    bool is_src) {
    const auto it = rows.find(box);
    if (it == rows.end()) return;
    for (const auto& p : it->second) {
      if (p.name == pad && p.is_src == is_src) return;
    }
    model::PadTemplateInfo added;
    added.name = pad;
    added.is_src = is_src;
    it->second.push_back(added);
  };
  for (const auto& l : graph.links()) {
    ensure(l.src.element, l.src.template_name, true);
    ensure(l.sink.element, l.sink.name, false);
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
    double width =
        std::max({bold_metrics.horizontalAdvance(Q(id)),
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
  std::vector<layoutengine::Edge> edges;
  for (const auto& l : graph.links()) {
    edges.push_back({l.src.element, l.sink.element});
  }
  const auto placed = layoutengine::LayOut(measured, edges);

  const qtui::Colors& c = qtui::Dark();
  for (const layoutengine::Box& m : measured) {
    const layoutengine::Placed at = placed.at(m.id);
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
      double y = under.top() + kNoteGap / 2;
      for (const std::string& line : notes->second) {
        Text(scene_, line, font,
             line == notes->second.front() ? c.text : c.muted,
             QPointF(under.left() + kInset, y));
        y += kNoteLine;
      }
    }
    QPainterPath outline;
    outline.addRoundedRect(box.rect, 6, 6);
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
    Text(scene_, What(graph, m.id), font, c.muted,
         box.rect.topLeft() + QPointF(kInset, 21));
    int sink_row = 0;
    int src_row = 0;
    for (const auto& p : rows[m.id]) {
      const int row = p.is_src ? src_row++ : sink_row++;
      const double y = box.rect.top() + kHeader + kRow * row + kRow / 2;
      const QPointF dot(p.is_src ? box.rect.right() : box.rect.left(), y);
      box.rows.push_back({p.name, p.is_src, dot});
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
    auto* item = new LinkItem(Curve(*a, *b));
    scene_.addItem(item);  // the scene owns it
    links_.push_back({l.src, item});
  }
  scene_.setSceneRect(scene_.itemsBoundingRect().adjusted(-40, -40, 40, 40));

  const bool gone =
      (std::holds_alternative<std::string>(selection_) &&
       !FindBox(std::get<std::string>(selection_))) ||
      (std::holds_alternative<model::SrcPadKey>(selection_) &&
       std::none_of(links_.begin(), links_.end(), [&](const Link& l) {
         return l.src == std::get<model::SrcPadKey>(selection_);
       }));
  if (gone) {
    selection_ = std::monostate{};
    emit Selected(selection_);
  }
  Paint();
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
  if (const auto* id = std::get_if<std::string>(&selection)) {
    const Box* b = FindBox(*id);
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

void CanvasView::mousePressEvent(QMouseEvent* event) {
  if (event->button() != Qt::LeftButton) {
    QGraphicsView::mousePressEvent(event);
    return;
  }
  const QPointF at = mapToScene(event->position().toPoint());
  const Box* box = nullptr;
  if (const Row* row = PadAt(at, &box); row && row->is_src) {
    drag_ = Drag{box->id, row->pad, row->dot, nullptr};
    drag_->line = scene_.addPath(Curve(row->dot, at),
                                 QPen(qtui::Dark().accent, 2, Qt::DashLine));
    return;
  }
  if (const Box* hit = BoxAt(at)) {
    Choose(hit->id);
    return;
  }
  if (const Link* link = LinkAt(at)) {
    Choose(link->src);
    return;
  }
  Choose(std::monostate{});
  QGraphicsView::mousePressEvent(event);  // the hand moves the view
}

void CanvasView::mouseMoveEvent(QMouseEvent* event) {
  if (!drag_) {
    QGraphicsView::mouseMoveEvent(event);
    return;
  }
  drag_->line->setPath(
      Curve(drag_->from, mapToScene(event->position().toPoint())));
}

void CanvasView::mouseReleaseEvent(QMouseEvent* event) {
  if (!drag_) {
    QGraphicsView::mouseReleaseEvent(event);
    return;
  }
  const Drag drag = *drag_;
  drag_.reset();
  scene_.removeItem(drag.line);
  delete drag.line;
  const QPointF at = mapToScene(event->position().toPoint());
  const Box* box = nullptr;
  if (const Row* row = PadAt(at, &box); row && !row->is_src) {
    emit LinkWanted(drag.box, drag.pad, box->id, row->pad);
  } else if (const Box* hit = BoxAt(at); hit && hit->id != drag.box) {
    emit LinkWanted(drag.box, drag.pad, hit->id, "");
  }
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
  const double factor = std::pow(1.15, event->angleDelta().y() / 120.0);
  scale(factor, factor);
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
      if (QRectF(r.dot - QPointF(kHit, kHit), QSizeF(2 * kHit, 2 * kHit))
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
  const qtui::Colors& c = qtui::Dark();
  const auto* id = std::get_if<std::string>(&selection_);
  for (const Box& b : boxes_) {
    const bool chosen = id && *id == b.id;
    b.frame->setPen(chosen ? QPen(c.accent, 2) : QPen(c.line, 1));
  }
  const auto* key = std::get_if<model::SrcPadKey>(&selection_);
  for (const Link& l : links_) {
    const bool chosen = key && *key == l.src;
    l.item->setPen(chosen ? QPen(c.text, 3) : QPen(c.link, 2));
    l.item->setZValue(chosen ? 2 : 1);
  }
}

}  // namespace gps::ui
