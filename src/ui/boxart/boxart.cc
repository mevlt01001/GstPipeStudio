// boxart.cc – see boxart.h.
// SPDX-License-Identifier: MIT
#include "ui/boxart/boxart.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>

#include <QBrush>
#include <QColor>
#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QPen>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <Qt>

#include "doc/pace/pace.h"
#include "qtui/icons.h"
#include "qtui/theme.h"
#include "ui/look/look.h"

namespace gps::ui {
namespace {

constexpr double kNarrow = 156;  // the narrowest box,
constexpr double kStep = 24;     // each wider one,
constexpr int kSteps = 6;        // and the widest: longer names are shortened
constexpr double kRound = 10;
constexpr double kSide = 10;  // words and icon, from the edge
constexpr double kIconGap = 8;
constexpr double kHead = 48;     // the icon, the name and the factory
constexpr double kFirst = 26;    // the first row of pads,
constexpr double kRow = 20;      // each other
constexpr double kPadSide = 13;  // a pad's name, from the edge
constexpr double kPadGap = 18;   // between a sink's and a src's name
constexpr double kMany = 9;      // the small "+" before a name
constexpr double kPace = 31;
constexpr double kBar = 3;
constexpr double kDot = 4;        // a pad's radius, without its line
constexpr double kPlusAway = 16;  // the "+" of a free pad, from its dot
constexpr double kNvidia = 3;     // its mark's radius
constexpr double kPill = 18;      // the word on the edge, how high

QString Q(const std::string& text) { return QString::fromStdString(text); }

QFont NameFont() {
  QFont font = qtui::UiFont(qtui::kNameSize);
  font.setBold(true);
  return font;
}
QFont SmallFont() { return qtui::UiFont(qtui::kSmallSize); }

double Wide(const QFont& font, const std::string& text) {
  return QFontMetricsF(font).horizontalAdvance(Q(text));
}

// What a pad's row needs from left to right, from the edge on.
double Wide(const QFont& font, const PadRow& pad) {
  return kPadSide + Wide(font, pad.name) + (pad.many ? kMany + 2 : 0);
}

double HeadWords() { return kSide + qtui::kIconSize + kIconGap; }

int RowsOf(const BoxFace& face) {
  const auto srcs = std::ranges::count(face.pads, true, &PadRow::is_src);
  return static_cast<int>(std::max<std::ptrdiff_t>(
      srcs, static_cast<std::ptrdiff_t>(face.pads.size()) - srcs));
}

QColor EdgeOf(const BoxFace& face) {
  const qtui::Colors& c = qtui::Current();
  if (face.chosen) return c.accent;
  if (face.mark == Mark::kSlowest) return c.warning;
  return face.mark == Mark::kProblem ? c.error : c.outline;
}

void Write(QPainter& p, const QFont& font, const QColor& color, QPointF left,
           const QString& text) {  // left: the middle of its left edge
  const QFontMetricsF metrics(font);
  p.setFont(font);
  p.setPen(color);
  p.drawText(left + QPointF(0, (metrics.ascent() - metrics.descent()) / 2),
             text);
}

void DrawHead(QPainter& p, const BoxFace& face, const QRectF& box) {
  const qtui::Colors& c = qtui::Current();
  qtui::DrawIcon(
      p, face.look.icon,
      QRectF(box.left() + kSide, box.top() + ((kHead - qtui::kIconSize) / 2),
             qtui::kIconSize, qtui::kIconSize),
      qtui::ColorOf(face.look.ink));
  const QPointF words(box.left() + HeadWords(), box.top() + (kHead / 2));
  const double room =
      box.right() - words.x() - kSide - (face.nvidia ? 4 * kNvidia : 0);
  const QString name =
      QFontMetricsF(NameFont()).elidedText(Q(face.name), Qt::ElideMiddle, room);
  Write(p, NameFont(), c.text, words - QPointF(0, 7.5), name);
  Write(p, SmallFont(), c.muted, words + QPointF(0, 8),
        QFontMetricsF(SmallFont())
            .elidedText(Q(face.what), Qt::ElideMiddle, room));
  if (!face.nvidia) return;
  p.setPen(Qt::NoPen);
  p.setBrush(c.nvidia);
  p.drawEllipse(QPointF(box.right() - kSide - kNvidia, words.y() - 7.5),
                kNvidia, kNvidia);
}

void DrawPlus(QPainter& p, QPointF at) {
  const qtui::Colors& c = qtui::Current();
  p.setPen(QPen(c.accent, 1.2));
  p.setBrush(c.accent_soft);
  p.drawEllipse(at, kPlus, kPlus);
  const double arm = kPlus / 2;
  p.setPen(QPen(c.accent, 1.5, Qt::SolidLine, Qt::RoundCap));
  p.drawLine(at - QPointF(arm, 0), at + QPointF(arm, 0));
  p.drawLine(at - QPointF(0, arm), at + QPointF(0, arm));
}

void DrawPads(QPainter& p, const BoxFace& face, const BoxShape& shape) {
  const qtui::Colors& c = qtui::Current();
  const QFont font = SmallFont();
  for (std::size_t i = 0; i < face.pads.size(); ++i) {
    const PadRow& pad = face.pads[i];
    const QPointF dot = shape.dots[i];
    const double wide = Wide(font, pad);
    double x = pad.is_src ? shape.size.width() - wide : kPadSide;
    if (pad.many) {
      qtui::DrawIcon(p, qtui::Icon::kPlus,
                     QRectF(x - 1, dot.y() - (kMany / 2), kMany, kMany),
                     c.muted);
      x += kMany + 2;
    }
    Write(p, font, c.muted, QPointF(x, dot.y()), Q(pad.name));
    p.setPen(QPen(c.accent, 2));
    p.setBrush(c.panel);
    p.drawEllipse(dot, kDot, kDot);
    if (pad.free) DrawPlus(p, PlusAt(dot));
  }
}

// How long it works for each picture, how many pass, and how much of the time
// between two it needs.
void DrawPace(QPainter& p, const BoxFace& face, const QRectF& line) {
  const qtui::Colors& c = qtui::Current();
  const QFont font = SmallFont();
  const double y = line.top() + 12.5;
  const bool slow = face.mark == Mark::kSlowest;
  Write(p, font, slow ? c.warning : c.text, QPointF(line.left() + kSide, y),
        Q(face.pace->works));
  Write(p, font, c.muted,
        QPointF(line.right() - kSide - Wide(font, face.pace->rate), y),
        Q(face.pace->rate));
  QRectF bar(line.left() + kSide, line.bottom() - 4 - kBar,
             line.width() - (2 * kSide), kBar);
  p.setPen(Qt::NoPen);
  p.setBrush(c.line);
  p.drawRoundedRect(bar, kBar / 2, kBar / 2);
  if (face.pace->share < 0) return;
  bar.setWidth(std::max(bar.width() * std::min(face.pace->share, 1.0), kBar));
  p.setBrush(slow ? c.warning : c.live);
  p.drawRoundedRect(bar, kBar / 2, kBar / 2);
}

QString WordOf(Mark mark) {
  return mark == Mark::kSlowest ? "slowest" : "problem";
}

QRectF PillOf(Mark mark, const QFont& font) {
  const double wide = QFontMetricsF(font).horizontalAdvance(WordOf(mark));
  return {kSide, -kPill * 0.6, wide + 16, kPill};
}

QFont PillFont() {
  QFont font = qtui::UiFont(qtui::kSmallSize - 0.4);
  font.setBold(true);
  return font;
}

void DrawPill(QPainter& p, Mark mark) {
  const qtui::Colors& c = qtui::Current();
  const QRectF pill = PillOf(mark, PillFont());
  p.setPen(Qt::NoPen);
  p.setBrush(mark == Mark::kSlowest ? c.warning : c.error);
  p.drawRoundedRect(pill, kPill / 2, kPill / 2);
  p.setFont(PillFont());
  p.setPen(c.panel);  // the ground of the box: read on both, in both schemes
  p.drawText(pill, Qt::AlignCenter, WordOf(mark));
}

}  // namespace

QPointF PlusAt(QPointF dot) { return dot + QPointF(kPlusAway, 0); }

BoxShape ShapeOf(const BoxFace& face) {
  const QFont small = SmallFont();
  double sinks = 0;
  double srcs = 0;
  bool plus = false;
  for (const PadRow& pad : face.pads) {
    double& side = pad.is_src ? srcs : sinks;
    side = std::max(side, Wide(small, pad));
    plus = plus || pad.free;
  }
  const double head =
      HeadWords() +
      std::max(Wide(NameFont(), face.name), Wide(small, face.what)) + kSide +
      (face.nvidia ? 4 * kNvidia : 0);
  const double needed = std::max(head, sinks + srcs + kPadGap);
  const double steps = std::ceil(std::max(needed - kNarrow, 0.0) / kStep);
  // Long names are shortened, pads are not: they are what is linked.
  const double most = std::max<double>(
      kSteps, std::ceil((sinks + srcs + kPadGap - kNarrow) / kStep));

  BoxShape shape;
  const double wide = kNarrow + (kStep * std::min(steps, most));
  double bottom = kHead;
  int sink = 0;
  int src = 0;
  for (const PadRow& pad : face.pads) {
    const int row = pad.is_src ? src++ : sink++;
    shape.dots.emplace_back(pad.is_src ? wide : 0,
                            kHead + (kFirst / 2) + (kRow * row));
  }
  if (const int rows = RowsOf(face); rows > 0) {
    bottom += kFirst + (kRow * (rows - 1));
  }
  if (face.pace) {
    shape.pace = QRectF(0, bottom, wide, kPace);
    bottom += kPace;
  }
  shape.size = {wide, bottom};
  // The dots, the edge's own width and the shadow; a "+"; a word on the edge.
  shape.reach = QRectF(QPointF(0, 0), shape.size)
                    .adjusted(-7, -3, plus ? kPlusAway + kPlus + 2 : 7, 5);
  if (face.mark != Mark::kNone) {
    shape.reach |= PillOf(face.mark, PillFont()).adjusted(-1, -1, 1, 1);
  }
  return shape;
}

void DrawBox(QPainter& p, const BoxFace& face, const BoxShape& shape) {
  constexpr int kShadowDark = 70;
  constexpr int kShadowLight = 26;
  const qtui::Colors& c = qtui::Current();
  const QRectF box(QPointF(0, 0), shape.size);
  p.setRenderHint(QPainter::Antialiasing);

  p.setPen(Qt::NoPen);
  p.setBrush(QColor(0, 0, 0, qtui::IsDark() ? kShadowDark : kShadowLight));
  p.drawRoundedRect(box.adjusted(0, 1, 0, 2), kRound, kRound);

  const bool strong = face.chosen || face.mark != Mark::kNone;
  const double half = strong ? 1 : 0.5;  // the line lies inside the box
  p.setPen(QPen(EdgeOf(face), 2 * half));
  p.setBrush(c.panel);
  p.drawRoundedRect(box.adjusted(half, half, -half, -half), kRound - half,
                    kRound - half);

  p.setRenderHint(QPainter::Antialiasing, false);
  p.setPen(QPen(c.line, 1));
  for (const double y : {kHead, shape.pace.top()}) {
    if (y < kHead || y >= box.bottom()) continue;
    p.drawLine(QPointF(2 * half, y), QPointF(box.right() - (2 * half) - 1, y));
  }
  p.setRenderHint(QPainter::Antialiasing);

  DrawHead(p, face, box);
  if (face.pace) DrawPace(p, face, shape.pace);
  DrawPads(p, face, shape);
  if (face.mark != Mark::kNone) DrawPill(p, face.mark);
}

}  // namespace gps::ui
