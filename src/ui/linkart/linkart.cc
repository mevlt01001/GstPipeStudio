// linkart.cc – see linkart.h.
// SPDX-License-Identifier: MIT
#include "ui/linkart/linkart.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

#include <QColor>
#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QPen>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QString>
#include <QTransform>
#include <Qt>

#include "qtui/theme.h"
#include "routing/routing.h"

namespace gps::ui {
namespace {

constexpr double kLine = 2;
constexpr double kChosen = 3;
constexpr double kDash = 8;
constexpr double kGap = kDashes - kDash;
constexpr double kNear = 5;   // this far from it the mouse is on it
constexpr double kAbove = 5;  // the words, over the line
constexpr double kWordSide = 3;

QFont WordFont() { return qtui::UiFont(qtui::kSmallSize - 0.4); }

QPointF PointOf(const routing::Point& p) { return {p.x, p.y}; }

std::vector<QRectF> Round(const routing::Way& way, double by) {
  std::vector<QRectF> pieces;
  for (std::size_t i = 1; i < way.size(); ++i) {
    pieces.push_back(QRectF(PointOf(way[i - 1]), PointOf(way[i]))
                         .normalized()
                         .adjusted(-by, -by, by, by));
  }
  return pieces;
}

// Dashes along it, as whole pixels of the screen: many a second are drawn, and
// a line that is level or upright needs nothing finer.
void DrawDashes(QPainter& p, const routing::Way& way, double thick,
                double passed, const QColor& color) {
  const QTransform to_screen = p.worldTransform();
  const double zoom = to_screen.m11();
  const double half = std::max(std::round(thick * zoom), 1.0) / 2;
  std::vector<QRectF> dashes;
  double at = -passed;  // the next dash begins there, along the piece
  for (std::size_t i = 1; i < way.size(); ++i) {
    const QPointF from = to_screen.map(PointOf(way[i - 1]));
    const QPointF to = to_screen.map(PointOf(way[i]));
    const QPointF by = to - from;
    const double length = std::abs(by.x()) + std::abs(by.y());
    if (length == 0) continue;
    const QPointF one = by / length;
    for (; at * zoom < length; at += kDash + kGap) {
      const double begin = std::max(at * zoom, 0.0);
      const double end = std::min((at + kDash) * zoom, length);
      if (end <= begin) continue;
      dashes.push_back(
          QRectF(from + (one * begin), from + (one * end))
              .normalized()
              .adjusted(-half * std::abs(one.y()), -half * std::abs(one.x()),
                        half * std::abs(one.y()), half * std::abs(one.x())));
    }
    at -= length / zoom + kDash + kGap;  // one may go on round the corner
  }
  p.save();
  p.resetTransform();
  p.setRenderHint(QPainter::Antialiasing, false);
  p.setPen(Qt::NoPen);
  p.setBrush(color);
  p.drawRects(dashes.data(), static_cast<int>(dashes.size()));
  p.restore();
}

}  // namespace

void DrawLink(QPainter& p, const routing::Way& way, const LinkFace& face) {
  const qtui::Colors& c = qtui::Current();
  const QColor color = face.chosen || face.drawn ? c.accent
                       : face.refused            ? c.error
                       : face.live               ? c.live
                                                 : c.link;
  const double thick = face.chosen || face.refused ? kChosen : kLine;
  if (face.live || face.drawn) {
    DrawDashes(p, way, thick, face.passed, color);
    return;
  }
  QPolygonF line;
  for (const routing::Point& at : way) line << PointOf(at);
  p.setRenderHint(QPainter::Antialiasing);
  p.setPen(QPen(color, thick, Qt::SolidLine, Qt::FlatCap, Qt::RoundJoin));
  p.setBrush(Qt::NoBrush);
  p.drawPolyline(line);
}

std::vector<QRectF> PiecesOf(const routing::Way& way) {
  return Round(way, kLine);
}

QRectF ReachOf(const routing::Way& way) {
  QRectF all;
  for (const QRectF& piece : PiecesOf(way)) all |= piece;
  return all;
}

bool Touches(const routing::Way& way, QPointF point) {
  return std::ranges::any_of(Round(way, kNear), [&](const QRectF& piece) {
    return piece.contains(point);
  });
}

QRectF WordsAt(const routing::Way& way, const std::vector<std::string>& lines) {
  const QFontMetricsF metrics(WordFont());
  double wide = 0;
  for (const std::string& line : lines) {
    wide =
        std::max(wide, metrics.horizontalAdvance(QString::fromStdString(line)));
  }
  const double high = metrics.height() * static_cast<double>(lines.size());
  const QPointF middle = PointOf(routing::MiddleOf(way));
  return {middle.x() - (wide / 2) - kWordSide, middle.y() - kAbove - high,
          wide + (2 * kWordSide), high};
}

void DrawWords(QPainter& p, const QRectF& at,
               const std::vector<std::string>& lines) {
  const qtui::Colors& c = qtui::Current();
  p.fillRect(at, c.background);  // the grid's dots are not read with them
  p.setFont(WordFont());
  p.setPen(c.muted);
  QRectF line = at;
  line.setHeight(at.height() / static_cast<double>(lines.size()));
  for (const std::string& text : lines) {
    p.drawText(line, Qt::AlignCenter, QString::fromStdString(text));
    line.translate(0, line.height());
  }
}

}  // namespace gps::ui
