// icons.cc – see icons.h.
// SPDX-License-Identifier: MIT
#include "qtui/icons.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <map>
#include <numbers>
#include <string_view>

#include <QBrush>
#include <QColor>
#include <QIcon>
#include <QIconEngine>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPixmap>
#include <QPointF>
#include <QRect>
#include <QRectF>
#include <QSize>
#include <Qt>

#include "qtui/theme.h"

namespace gps::qtui {
namespace {

constexpr double kLine = 1.6;

struct Drawing {
  std::string_view path;
  bool filled = false;
};

Drawing DrawingOf(Icon icon) {
  switch (icon) {
    case Icon::kElements:
      return {
          "M3.5 2h3a1.5 1.5 0 0 1 1.5 1.5v3a1.5 1.5 0 0 1-1.5 1.5h-3"
          "a1.5 1.5 0 0 1-1.5-1.5v-3a1.5 1.5 0 0 1 1.5-1.5z"
          "M11.5 2h3a1.5 1.5 0 0 1 1.5 1.5v3a1.5 1.5 0 0 1-1.5 1.5h-3"
          "a1.5 1.5 0 0 1-1.5-1.5v-3a1.5 1.5 0 0 1 1.5-1.5z"
          "M3.5 10h3a1.5 1.5 0 0 1 1.5 1.5v3a1.5 1.5 0 0 1-1.5 1.5h-3"
          "a1.5 1.5 0 0 1-1.5-1.5v-3a1.5 1.5 0 0 1 1.5-1.5z"
          "M13 10v6M10 13h6"};
    case Icon::kFolder:
      return {
          "M2 5a1.5 1.5 0 0 1 1.5-1.5H7l2 2h5.5A1.5 1.5 0 0 1 16 7v6.5"
          "A1.5 1.5 0 0 1 14.5 15h-11A1.5 1.5 0 0 1 2 13.5z"};
    case Icon::kHistory:
      return {"M2.5 9a6.5 6.5 0 1 1 13 0a6.5 6.5 0 1 1-13 0M9 5v4l3 2"};
    case Icon::kSettings:
      return {
          "M6.8 9a2.2 2.2 0 1 1 4.4 0a2.2 2.2 0 1 1-4.4 0M7.7 4L7.8 2.1"
          "L10.2 2.1L10.3 4L11.7 4.5L13.1 3.3L14.7 4.9L13.5 6.3L14 7.7"
          "L15.9 7.8L15.9 10.2L14 10.3L13.5 11.7L14.7 13.1L13.1 14.7"
          "L11.7 13.5L10.3 14L10.2 15.9L7.8 15.9L7.7 14L6.3 13.5L4.9 14.7"
          "L3.3 13.1L4.5 11.7L4 10.3L2.1 10.2L2.1 7.8L4 7.7L4.5 6.3L3.3 4.9"
          "L4.9 3.3L6.3 4.5z"};
    case Icon::kHelp:
      return {
          "M2.5 9a6.5 6.5 0 1 1 13 0a6.5 6.5 0 1 1-13 0"
          "M7 7.2a2 2 0 1 1 2.8 1.9c-.5.3-.8.7-.8 1.4M9 12.7v.1"};
    case Icon::kUndo:
      return {"M6 4L3 7l3 3M3 7h7.5a3.5 3.5 0 0 1 0 7H8"};
    case Icon::kRedo:
      return {"M12 4l3 3-3 3M15 7H7.5a3.5 3.5 0 0 0 0 7H10"};
    case Icon::kSearch:
      return {"M3.5 8a4.5 4.5 0 1 1 9 0a4.5 4.5 0 1 1-9 0M11.5 11.5L15 15"};
    case Icon::kChoices:
      return {
          "M2.5 5.5h6M13 5.5h2.5M2.5 12.5h2.5M9.5 12.5h6"
          "M8.7 5.5a2 2 0 1 1 4 0a2 2 0 1 1-4 0"
          "M5.2 12.5a2 2 0 1 1 4 0a2 2 0 1 1-4 0"};
    case Icon::kCheck:
      return {"M4 9.5l3.5 3.5L14 5.5"};
    case Icon::kDot:
      return {"M5.5 9a3.5 3.5 0 1 1 7 0a3.5 3.5 0 1 1-7 0", true};
    case Icon::kRun:
      return {"M6 3.5v11l8.5-5.5z", true};
    case Icon::kStop:
      return {
          "M6.5 5h5a1.5 1.5 0 0 1 1.5 1.5v5a1.5 1.5 0 0 1-1.5 1.5h-5"
          "a1.5 1.5 0 0 1-1.5-1.5v-5a1.5 1.5 0 0 1 1.5-1.5z",
          true};
    case Icon::kProblem:
      return {"M2.5 9a6.5 6.5 0 1 1 13 0a6.5 6.5 0 1 1-13 0M9 5.5v4M9 12.4v.1"};
    case Icon::kWarning:
      return {"M9 3L16 15H2zM9 8v3M9 13v.1"};
    case Icon::kClose:
      return {"M5 5l8 8M13 5l-8 8"};
    case Icon::kPlus:
      return {"M9 4v10M4 9h10"};
    case Icon::kMinus:
      return {"M4 9h10"};
    case Icon::kUp:
      return {"M5 11l4-4 4 4"};
    case Icon::kDown:
      return {"M5 7l4 4 4-4"};
    case Icon::kRight:
      return {"M7 5l4 4-4 4"};
    case Icon::kReset:
      return {"M4 3.5v3.5h3.5M4.3 7A5.5 5.5 0 1 1 3.6 10.3"};
    case Icon::kOutside:
      return {"M6 12L13 5M7.5 4.5H13.5V10.5"};
    case Icon::kPencil:
      return {
          "M3 15l.8-3.2L12 3.6a1.2 1.2 0 0 1 1.7 0l.7.7"
          "a1.2 1.2 0 0 1 0 1.7L6.2 14.2zM10.5 5.1l2.4 2.4"};
    case Icon::kLock:
      return {
          "M5 8h8a1.2 1.2 0 0 1 1.2 1.2v4.6a1.2 1.2 0 0 1-1.2 1.2"
          "h-8a1.2 1.2 0 0 1-1.2-1.2v-4.6a1.2 1.2 0 0 1 1.2-1.2z"
          "M6 8V6a3 3 0 0 1 6 0v2"};
    case Icon::kPipeline:
      return {
          "M4.5 2.5h6l4 4v7.5a1.5 1.5 0 0 1-1.5 1.5h-8.5"
          "a1.5 1.5 0 0 1-1.5-1.5v-10a1.5 1.5 0 0 1 1.5-1.5z"
          "M10.5 2.5v4h4M6 11h6"};
    case Icon::kMinimize:
      return {"M4 9h10"};
    case Icon::kMaximize:
      return {"M4.5 4.5h9v9h-9z"};
    case Icon::kRestore:
      return {"M4 6.5h7.5v7.5h-7.5zM6.5 6.5V4h7.5v7.5h-2.5"};
    case Icon::kSource:
      return {
          "M2.5 9a3.5 3.5 0 1 1 7 0a3.5 3.5 0 1 1-7 0"
          "M9.5 9H16M13.5 6.5L16 9l-2.5 2.5"};
    case Icon::kSink:
      return {
          "M2 9h6.5M6 6.5L8.5 9L6 11.5"
          "M11.5 3.5h2.5a1.5 1.5 0 0 1 1.5 1.5v8a1.5 1.5 0 0 1"
          "-1.5 1.5h-2.5a1.5 1.5 0 0 1-1.5-1.5v-8"
          "a1.5 1.5 0 0 1 1.5-1.5z"};
    case Icon::kFilter:
      return {"M3 6h9M10 3.5L12.5 6L10 8.5M15 12H6M8 9.5L5.5 12L8 14.5"};
    case Icon::kCodec:
      return {"M3 3v12M15 3v12M9 5v8M6 9h6"};
    case Icon::kQueue:
      return {"M4 4v10M7.5 4v10M11 4v10M14.5 6.5L16 9l-1.5 2.5"};
    case Icon::kBranch:
      return {
          "M2.5 9h4c3 0 2-5 5-5h3.5M6.5 9c3 0 2 5 5 5h3.5"
          "M13 2l2 2-2 2M13 12l2 2-2 2"};
    case Icon::kAi:
      return {
          "M3 6V4.5A1.5 1.5 0 0 1 4.5 3H6M12 3h1.5A1.5 1.5 0 0 1 15 4.5V6"
          "M15 12v1.5a1.5 1.5 0 0 1-1.5 1.5H12M6 15H4.5A1.5 1.5 0 0 1 3 13.5V12"
          "M6.5 9a2.5 2.5 0 1 1 5 0a2.5 2.5 0 1 1-5 0"};
    case Icon::kSound:
      return {"M3 7.5v3M6 5v8M9 3v12M12 5.5v7M15 7.5v3"};
    case Icon::kOwn:
      return {
          "M9 2.5l1.9 4 4.4.6-3.2 3 .8 4.4L9 12.4l-3.9 2.1.8-4.4"
          "-3.2-3 4.4-.6z"};
    case Icon::kTemplate:
      return {
          "M3 5.5h3a1 1 0 0 1 1 1v5a1 1 0 0 1-1 1h-3a1 1 0 0 1-1-1v-5"
          "a1 1 0 0 1 1-1zM12 5.5h3a1 1 0 0 1 1 1v5a1 1 0 0 1-1 1h-3"
          "a1 1 0 0 1-1-1v-5a1 1 0 0 1 1-1zM7 9h4"};
  }
  return {};
}

// A part of a circle, as SVG says it: from where the path is, to `to`.
void Arc(QPainterPath& path, double radius, bool large, bool sweep,
         QPointF to) {
  const QPointF from = path.currentPosition();
  const QPointF half = (from - to) / 2;
  const double square = half.x() * half.x() + half.y() * half.y();
  if (square == 0) return;
  const double r = std::max(radius, std::sqrt(square));
  const double away =
      std::sqrt(std::max(0.0, r * r / square - 1)) * (large == sweep ? -1 : 1);
  const QPointF middle = (from + to) / 2 + QPointF(half.y(), -half.x()) * away;
  const auto angle = [&middle](QPointF p) {
    return std::atan2(p.y() - middle.y(), p.x() - middle.x()) * 180 /
           std::numbers::pi;
  };
  double turn = angle(to) - angle(from);
  if (sweep && turn < 0) turn += 360;
  if (!sweep && turn > 0) turn -= 360;
  path.arcTo(QRectF(middle.x() - r, middle.y() - r, 2 * r, 2 * r), -angle(from),
             -turn);
}

// Path data: M L H V C A Z, big for places, small for steps.
class Reader {
 public:
  explicit Reader(std::string_view text) : rest_(text) {}

  QPainterPath Read() {
    char command = 0;
    while (Skip(), !rest_.empty()) {
      if (std::isalpha(static_cast<unsigned char>(rest_.front())) != 0) {
        command = rest_.front();
        rest_.remove_prefix(1);
      }
      Do(command);
      if (command == 'M') command = 'L';  // more points are lines
      if (command == 'm') command = 'l';
    }
    return path_;
  }

 private:
  void Do(char command) {
    const QPointF here = path_.currentPosition();
    const QPointF base = std::islower(static_cast<unsigned char>(command)) != 0
                             ? here
                             : QPointF();
    switch (std::toupper(static_cast<unsigned char>(command))) {
      case 'M':
        path_.moveTo(base + Point());
        break;
      case 'L':
        path_.lineTo(base + Point());
        break;
      case 'H':
        path_.lineTo(base.x() + Number(), here.y());
        break;
      case 'V':
        path_.lineTo(here.x(), base.y() + Number());
        break;
      case 'C': {
        const QPointF one = base + Point();
        const QPointF two = base + Point();
        path_.cubicTo(one, two, base + Point());
        break;
      }
      case 'A': {
        const double radius = Number();
        Number();  // the same: a circle's
        Number();  // turned: no matter
        const bool large = Number() != 0;
        const bool sweep = Number() != 0;
        Arc(path_, radius, large, sweep, base + Point());
        break;
      }
      case 'Z':
        path_.closeSubpath();
        break;
      default:
        rest_ = {};  // not a path
        break;
    }
  }

  void Skip() {
    const auto at = rest_.find_first_not_of(" ,\n");
    rest_.remove_prefix(std::min(at, rest_.size()));
  }

  double Number() {
    Skip();
    double value = 0;
    const auto [end, error] =
        std::from_chars(rest_.data(), rest_.data() + rest_.size(), value);
    if (end == rest_.data()) {
      rest_ = {};
      return 0;
    }
    rest_.remove_prefix(static_cast<std::size_t>(end - rest_.data()));
    return value;
  }

  QPointF Point() {
    const double x = Number();
    return {x, Number()};
  }

  std::string_view rest_;
  QPainterPath path_;
};

// Drawn when it is shown, so in the scheme of that moment.
class Engine : public QIconEngine {
 public:
  Engine(Icon icon, Ink ink) : icon_(icon), ink_(ink) {}

  void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode,
             QIcon::State state) override {
    const QColor color = mode == QIcon::Disabled ? Current().disabled
                         : state == QIcon::On    ? Current().accent
                                                 : ColorOf(ink_);
    DrawIcon(*painter, icon_, rect, color);
  }
  QPixmap pixmap(const QSize& size, QIcon::Mode mode,
                 QIcon::State state) override {
    QPixmap drawn(size);
    drawn.fill(Qt::transparent);
    QPainter painter(&drawn);
    paint(&painter, QRect({0, 0}, size), mode, state);
    return drawn;
  }
  QIconEngine* clone() const override { return new Engine(icon_, ink_); }

 private:
  Icon icon_;
  Ink ink_;
};

// The mark as scripts/make_brand.py draws it, in its square of 128: three
// arcs, the elements of a G, and a link that goes into a live pad.
class MarkEngine : public QIconEngine {
 public:
  void paint(QPainter* p, const QRect& rect, QIcon::Mode /*mode*/,
             QIcon::State /*state*/) override {
    const double side = std::min(rect.width(), rect.height());
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->translate(QRectF(rect).center() - QPointF(side, side) / 2);
    p->scale(side / 128, side / 128);
    p->setPen(QPen(QColor("#2a302e"), 3));
    p->setBrush(QColor("#171b1a"));
    p->drawRoundedRect(QRectF(2, 2, 124, 124), 28, 28);
    p->setBrush(Qt::NoBrush);
    const QRectF ring(30, 30, 68, 68);
    QPainterPath arcs;
    for (const double begin : {40.0, 141.67, 243.33}) {
      arcs.arcMoveTo(ring, begin);
      arcs.arcTo(ring, begin, 71.67);
    }
    p->setPen(QPen(QColor("#e6ebe8"), 11, Qt::SolidLine, Qt::RoundCap));
    p->drawPath(arcs);
    const QColor live("#6edc9f");
    QPainterPath link;
    link.arcMoveTo(ring, -15);
    link.arcTo(ring, -15, 15);
    link.lineTo(72, 64);
    p->setPen(QPen(live, 11, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p->drawPath(link);
    p->setPen(Qt::NoPen);
    p->setBrush(live);
    p->drawEllipse(QPointF(64, 64), 9, 9);
    p->restore();
  }
  QPixmap pixmap(const QSize& size, QIcon::Mode mode,
                 QIcon::State state) override {
    QPixmap drawn(size);
    drawn.fill(Qt::transparent);
    QPainter painter(&drawn);
    paint(&painter, QRect({0, 0}, size), mode, state);
    return drawn;
  }
  QIconEngine* clone() const override { return new MarkEngine; }
};

}  // namespace

QColor ColorOf(Ink ink) {
  const Colors& c = Current();
  switch (ink) {
    case Ink::kText:
      return c.text;
    case Ink::kMuted:
      return c.muted;
    case Ink::kAccent:
      return c.accent;
    case Ink::kLive:
      return c.live;
    case Ink::kWarning:
      return c.warning;
    case Ink::kError:
      return c.error;
    case Ink::kOnRun:
      return c.on_run;
    case Ink::kSink:
      return c.sink;
    case Ink::kCodec:
      return c.codec;
    case Ink::kNvidia:
      return c.nvidia;
  }
  return c.text;
}

QPainterPath PathOf(Icon icon) {
  static std::map<Icon, QPainterPath> known;  // read once each
  const auto [it, fresh] = known.try_emplace(icon);
  if (fresh) it->second = Reader(DrawingOf(icon).path).Read();
  return it->second;
}

void DrawIcon(QPainter& painter, Icon icon, const QRectF& in,
              const QColor& color) {
  const double side = std::min(in.width(), in.height());
  painter.save();
  painter.setRenderHint(QPainter::Antialiasing);
  painter.translate(in.center() - QPointF(side, side) / 2);
  painter.scale(side / kIconSize, side / kIconSize);
  painter.setPen(
      QPen(color, kLine, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  painter.setBrush(DrawingOf(icon).filled ? QBrush(color)
                                          : QBrush(Qt::NoBrush));
  painter.drawPath(PathOf(icon));
  painter.restore();
}

void DrawBadge(QPainter& painter, Icon icon, Ink ink, const QRectF& square) {
  const double radius = square.width() * 0.27;
  painter.save();
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setPen(Qt::NoPen);
  painter.setBrush(Current().box);
  painter.drawRoundedRect(square, radius, radius);
  painter.restore();
  const double side = square.width() * 0.68;
  QRectF inside(0, 0, side, side);
  inside.moveCenter(square.center());
  DrawIcon(painter, icon, inside, ColorOf(ink));
}

QIcon IconOf(Icon icon, Ink ink) { return QIcon(new Engine(icon, ink)); }

QIcon Mark() { return QIcon(new MarkEngine); }

}  // namespace gps::qtui
