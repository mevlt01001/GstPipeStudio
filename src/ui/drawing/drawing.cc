// drawing.cc – see drawing.h.
// SPDX-License-Identifier: MIT
#include "ui/drawing/drawing.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <QBrush>
#include <QColor>
#include <QGraphicsItem>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QPainter>
#include <QPen>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QStyleOptionGraphicsItem>
#include <QWidget>
#include <Qt>

#include "doc/arrangement/arrangement.h"
#include "doc/diagram/diagram.h"
#include "doc/pace/pace.h"
#include "layoutengine/layoutengine.h"
#include "model/catalog/catalog.h"
#include "model/graph/graph.h"
#include "model/kind/kind.h"
#include "model/padkey/padkey.h"
#include "nvidia/badge/badge.h"
#include "qtui/theme.h"
#include "routing/routing.h"
#include "ui/boxart/boxart.h"
#include "ui/linkart/linkart.h"
#include "ui/look/look.h"

namespace gps::ui {
namespace {

constexpr double kHit = 8;       // how near a dot a press takes it
constexpr double kStep = 3;      // the dashes go on by this
constexpr double kFaded = 0.25;  // how much is left of what is not looked for
// What lies over what: the links' words over the links, the boxes over both,
// what the hand draws over all.
constexpr double kChosenLink = 1;
constexpr double kOverLinks = 2;
constexpr double kOverWords = 3;
constexpr double kLifted = 4;
constexpr double kOverAll = 5;

QString Q(const std::string& text) { return QString::fromStdString(text); }

// What the box is: an element's factory, a reference's template.
std::string What(const model::Graph& graph, const std::string& id) {
  if (const model::Graph::Element* e = graph.Find(id)) return e->factory;
  for (const model::Graph::Template& t : graph.templates()) {
    const std::string* name = t.Get("template");
    if (t.id == id && name) return "template " + *name;
  }
  return "";
}

BoxFace FaceOf(const model::Graph& graph, const doc::DiagramBox& box,
               const Kinds& kinds) {
  const model::Graph::Element* e = graph.Find(box.id);
  const auto kind = kinds.find(box.id);
  BoxFace face{.name = box.id, .what = What(graph, box.id)};
  face.look = LookOf(!e                    ? model::Kind::kTemplate
                     : kind == kinds.end() ? model::Kind::kFilter
                                           : kind->second);
  face.nvidia = e && nvidia::Badge("", e->factory);
  for (const model::PadTemplateInfo& pad : box.pads) {
    const bool leads =
        std::ranges::any_of(graph.links(), [&](const model::Graph::Link& l) {
          return l.src.element == box.id && l.src.template_name == pad.name;
        });
    face.pads.push_back({pad.name, pad.is_src,
                         pad.presence == model::PadPresence::kRequest,
                         pad.is_src && !leads});
  }
  return face;
}

}  // namespace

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

class Drawing::Box : public QGraphicsItem {
 public:
  explicit Box(BoxFace face) : face_(std::move(face)), shape_(ShapeOf(face_)) {
    // The links flow beside it: it is not painted anew for that.
    setCacheMode(QGraphicsItem::DeviceCoordinateCache);
    setZValue(kOverWords);
  }
  QRectF boundingRect() const override { return shape_.reach; }
  void paint(QPainter* p, const QStyleOptionGraphicsItem* /*option*/,
             QWidget* /*widget*/) override {
    DrawBox(*p, face_, shape_);
  }

  const std::string& Name() const { return face_.name; }
  const BoxFace& Face() const { return face_; }
  const BoxShape& Form() const { return shape_; }
  QRectF Rect() const { return {pos(), shape_.size}; }
  doc::BoxSize Size() const {
    doc::BoxSize size{shape_.size.width(), shape_.size.height(), {}};
    for (std::size_t i = 0; i < face_.pads.size(); ++i) {
      size.pads[face_.pads[i].name] = shape_.dots[i].y();
    }
    return size;
  }
  Pad PadOf(std::size_t row) const {
    const PadRow& pad = face_.pads[row];
    return {face_.name, pad.name, pad.is_src, pos() + shape_.dots[row]};
  }

  void Become(const BoxFace& face) {
    prepareGeometryChange();
    face_ = face;
    shape_ = ShapeOf(face_);
    update();
  }
  // Only what it says of its pace: most of it stays as it is.
  void Tell(const doc::Pace& pace) {
    if (face_.pace == pace) return;
    face_.pace = pace;
    update(shape_.pace);
  }

 private:
  BoxFace face_;
  BoxShape shape_;
};

class Drawing::Link : public QGraphicsItem {
 public:
  explicit Link(model::SrcPadKey src) : src_(std::move(src)) {}
  QRectF boundingRect() const override { return ReachOf(way_); }
  void paint(QPainter* p, const QStyleOptionGraphicsItem* /*option*/,
             QWidget* /*widget*/) override {
    if (!way_.empty()) DrawLink(*p, way_, face_);
  }

  const model::SrcPadKey& Src() const { return src_; }
  const routing::Way& GetWay() const { return way_; }
  LinkFace& Face() { return face_; }
  void Go(routing::Way way) {
    prepareGeometryChange();
    way_ = std::move(way);
    update();
  }

 private:
  model::SrcPadKey src_;
  routing::Way way_;
  LinkFace face_;
};

class Drawing::Words : public QGraphicsItem {
 public:
  Words(const QRectF& at, const LinkNote& note) : at_(at), lines_(note.lines) {
    setZValue(kOverLinks);
  }
  QRectF boundingRect() const override { return at_; }
  void paint(QPainter* p, const QStyleOptionGraphicsItem* /*option*/,
             QWidget* /*widget*/) override {
    DrawWords(*p, at_, lines_);
  }

 private:
  QRectF at_;
  std::vector<std::string> lines_;
};

class Drawing::Drawn : public QGraphicsItem {
 public:
  Drawn() { setZValue(kOverAll); }
  QRectF boundingRect() const override { return ReachOf(way_); }
  void paint(QPainter* p, const QStyleOptionGraphicsItem* /*option*/,
             QWidget* /*widget*/) override {
    DrawLink(*p, way_, {.drawn = true});
  }
  void Go(QPointF from, QPointF to) {
    prepareGeometryChange();
    way_ =
        routing::Ways({}, {{{from.x(), from.y()}, {to.x(), to.y()}}}).front();
    update();
  }

 private:
  routing::Way way_;
};

Drawing::Drawing() {
  // Few things that are often moved: looked through faster than sorted.
  setItemIndexMethod(QGraphicsScene::NoIndex);
}

Drawing::~Drawing() = default;

void Drawing::Show(const model::Graph& graph, const Pads& pads,
                   const Kinds& kinds) {
  clear();
  boxes_.clear();
  names_.clear();
  links_.clear();
  words_.clear();
  sizes_.clear();
  band_ = nullptr;
  drawn_ = nullptr;
  graph_ = graph;
  for (const doc::DiagramBox& b : doc::BoxesOf(graph, pads)) {
    BoxFace face = FaceOf(graph, b, kinds);
    if (!paces_.empty()) face.pace = paces_[b.id];
    const auto mark = marks_.find(b.id);
    if (mark != marks_.end()) face.mark = mark->second;
    auto* box = new Box(std::move(face));  // the scene owns it
    addItem(box);
    sizes_[b.id] = box->Size();
    names_.insert(b.id);
    boxes_.push_back(box);
  }
  for (const model::Graph::Link& l : graph.links()) {
    auto* link = new Link(l.src);
    link->Face().live = flowing_;
    addItem(link);
    links_.push_back(link);
  }
  Light(lit_);
}

void Drawing::Put(const doc::Places& places) {
  places_ = places;
  for (Box* box : boxes_) {
    const auto at = places.find(box->Name());
    if (at != places.end()) box->setPos(at->second.x, at->second.y);
    box->setZValue(kOverWords);
  }
  Route();
}

void Drawing::Lift(const Boxes& boxes, QPointF by) {
  for (Box* box : boxes_) {
    const auto at = places_.find(box->Name());
    if (!boxes.contains(box->Name()) || at == places_.end()) continue;
    box->setPos(QPointF(at->second.x, at->second.y) + by);
    box->setZValue(kLifted);
  }
  Route();
}

void Drawing::Route() {
  doc::Places places;
  for (const Box* box : boxes_) {
    places[box->Name()] = {box->pos().x(), box->pos().y()};
  }
  std::vector<routing::Way> ways = doc::WaysOf(graph_, sizes_, places);
  for (std::size_t i = 0; i < links_.size(); ++i) {
    links_[i]->Go(std::move(ways[i]));
  }
  PlaceWords();
}

void Drawing::PlaceWords() {
  for (Words* words : std::exchange(words_, {})) delete words;
  for (Link* link : links_) {
    const auto note = notes_.find(link->Src());
    const bool refused = note != notes_.end() && note->second.refused;
    if (link->Face().refused == refused) continue;
    link->Face().refused = refused;
    link->update();
  }
  std::vector<QRectF> taken;
  for (const Box* box : boxes_) taken.push_back(box->Rect());
  for (const Link* link : links_) {
    const auto note = notes_.find(link->Src());
    if (note == notes_.end() || note->second.lines.empty()) continue;
    if (link->GetWay().empty()) continue;
    const QRectF at = WordsAt(link->GetWay(), note->second.lines);
    if (std::ranges::any_of(
            taken, [&](const QRectF& other) { return other.intersects(at); })) {
      continue;
    }
    taken.push_back(at);
    words_.push_back(new Words(at, note->second));
    words_.back()->setOpacity(link->opacity());
    addItem(words_.back());
  }
}

bool Drawing::ShowPaces(const Paces& paces) {
  const bool same = paces.empty() == paces_.empty();
  paces_ = paces;
  for (Box* box : boxes_) {
    if (same && !paces.empty()) {
      box->Tell(paces_[box->Name()]);
    } else if (!same) {
      BoxFace face = box->Face();
      face.pace.reset();
      if (!paces.empty()) face.pace = paces_[box->Name()];
      box->Become(face);
      sizes_[box->Name()] = box->Size();
    }
  }
  return !same;
}

void Drawing::ShowMarks(const Marks& marks) {
  marks_ = marks;
  for (Box* box : boxes_) {
    const auto it = marks.find(box->Name());
    BoxFace face = box->Face();
    face.mark = it == marks.end() ? Mark::kNone : it->second;
    if (face.mark != box->Face().mark) box->Become(face);
  }
}

void Drawing::ShowWords(const LinkNotes& notes) {
  notes_ = notes;
  PlaceWords();
}

void Drawing::Choose(const Selection& selection, const Selection& over) {
  const Boxes chosen = BoxesIn(selection);
  for (Box* box : boxes_) {
    BoxFace face = box->Face();
    face.chosen = chosen.contains(face.name) || over == Selection(face.name);
    if (face.chosen != box->Face().chosen) box->Become(face);
  }
  for (Link* link : links_) {
    const Selection it = link->Src();
    const bool on = it == selection || it == over;
    if (on == link->Face().chosen) continue;
    link->Face().chosen = on;
    link->setZValue(on ? kChosenLink : 0);
    link->update();
  }
}

void Drawing::Light(const std::optional<Boxes>& boxes) {
  lit_ = boxes;
  const auto look = [&](QGraphicsItem* item, bool lit) {
    item->setOpacity(lit || !boxes ? 1 : kFaded);
  };
  for (Box* box : boxes_) look(box, boxes && boxes->contains(box->Name()));
  for (Link* link : links_) look(link, false);
  for (Words* words : words_) look(words, false);
}

void Drawing::Flow(bool on) {
  flowing_ = on;
  passed_ = 0;
  for (Link* link : links_) {
    link->Face().live = on;
    link->Face().passed = 0;
    link->update();
  }
}

std::vector<QRectF> Drawing::Pass() {
  passed_ = std::fmod(passed_ + kStep, kDashes);
  std::vector<QRectF> where;
  for (Link* link : links_) {
    link->Face().passed = passed_;
    const std::vector<QRectF> pieces = PiecesOf(link->GetWay());
    where.insert(where.end(), pieces.begin(), pieces.end());
  }
  return where;
}

void Drawing::Redraw() {
  for (QGraphicsItem* item : items()) item->update();
}

void Drawing::ShowBand(const std::optional<QRectF>& band) {
  if (!band) {
    delete std::exchange(band_, nullptr);
    return;
  }
  if (!band_) {
    constexpr int kThin = 30;
    QColor fill = qtui::Current().accent;
    fill.setAlpha(kThin);
    band_ = addRect(*band, QPen(qtui::Current().accent, 1, Qt::DashLine),
                    QBrush(fill));
    band_->setZValue(kOverAll);
  }
  band_->setRect(*band);
}

void Drawing::ShowDrawn(const std::optional<QPointF>& from, QPointF to) {
  if (!from) {
    delete std::exchange(drawn_, nullptr);
    return;
  }
  if (!drawn_) {
    drawn_ = new Drawn;
    addItem(drawn_);
  }
  drawn_->Go(*from, to);
}

QRectF Drawing::Extent() const {
  QRectF all;
  for (const Box* box : boxes_) all |= box->Rect();
  for (const Link* link : links_) all |= ReachOf(link->GetWay());
  return all;
}

const Drawing::Box* Drawing::Find(const std::string& id) const {
  const auto it = std::ranges::find(boxes_, id, &Box::Name);
  return it == boxes_.end() ? nullptr : *it;
}

std::optional<QRectF> Drawing::RectOf(const Selection& selection) const {
  QRectF all;
  for (const std::string& id : BoxesIn(selection)) {
    if (const Box* box = Find(id)) all |= box->Rect();
  }
  if (const auto* src = std::get_if<model::SrcPadKey>(&selection)) {
    for (const Link* link : links_) {
      if (link->Src() == *src) all |= ReachOf(link->GetWay());
    }
  }
  return all.isNull() ? std::nullopt : std::optional(all);
}

Boxes Drawing::In(const QRectF& area) const {
  Boxes found;
  for (const Box* box : boxes_) {
    if (box->Rect().intersects(area)) found.insert(box->Name());
  }
  return found;
}

bool Drawing::Has(const model::SrcPadKey& link) const {
  return std::ranges::any_of(links_,
                             [&](const Link* l) { return l->Src() == link; });
}

std::optional<QPointF> Drawing::DotOf(const std::string& box,
                                      const std::string& pad) const {
  const Box* b = Find(box);
  if (!b) return std::nullopt;
  for (std::size_t i = 0; i < b->Face().pads.size(); ++i) {
    if (b->Face().pads[i].name == pad) return b->PadOf(i).dot;
  }
  return std::nullopt;
}

std::optional<QPointF> Drawing::MiddleOf(const model::SrcPadKey& link) const {
  for (const Link* l : links_) {
    if (l->Src() != link || l->GetWay().empty()) continue;
    const routing::Point at = routing::MiddleOf(l->GetWay());
    return QPointF(at.x, at.y);
  }
  return std::nullopt;
}

std::optional<std::string> Drawing::BoxAt(QPointF point) const {
  for (const Box* box : boxes_) {
    if (box->Rect().contains(point)) return box->Name();
  }
  return std::nullopt;
}

std::optional<Drawing::Pad> Drawing::PadAt(QPointF point) const {
  for (const Box* box : boxes_) {
    if (!box->boundingRect().translated(box->pos()).contains(point)) continue;
    for (std::size_t i = 0; i < box->Face().pads.size(); ++i) {
      const Pad pad = box->PadOf(i);
      const double right =
          box->Face().pads[i].free ? PlusAt({0, 0}).x() + kPlus : kHit;
      if (QRectF(pad.dot - QPointF(kHit, kHit), pad.dot + QPointF(right, kHit))
              .contains(point)) {
        return pad;
      }
    }
  }
  return std::nullopt;
}

std::optional<model::SrcPadKey> Drawing::LinkAt(QPointF point) const {
  for (const Link* link : links_) {
    if (Touches(link->GetWay(), point)) return link->Src();
  }
  return std::nullopt;
}

Selection Drawing::Under(QPointF point) const {
  if (const auto box = BoxAt(point)) return *box;
  if (const auto link = LinkAt(point)) return *link;
  return std::monostate{};
}

std::string Drawing::TipAt(QPointF point) const {
  if (const auto pad = PadAt(point)) {
    return pad->is_src ? "<b>" + pad->name + "</b>: what " + pad->box +
                             " gives out.<br>Click it to choose what comes "
                             "next, or drag it to another element."
                       : "<b>" + pad->name + "</b>: what " + pad->box +
                             " takes in.<br>Drag another element's output "
                             "here.";
  }
  if (const auto id = BoxAt(point)) {
    const Box* box = Find(*id);
    if (box->Face().pace &&
        box->Form().pace.translated(box->pos()).contains(point)) {
      return doc::PaceHelp();
    }
    return "<b>" + Q(*id).toHtmlEscaped().toStdString() + "</b><br>" +
           Q(box->Face().what).toHtmlEscaped().toStdString();
  }
  if (const auto link = LinkAt(point)) {
    const auto note = notes_.find(*link);
    if (note != notes_.end()) return note->second.help;
  }
  return "";
}

}  // namespace gps::ui
