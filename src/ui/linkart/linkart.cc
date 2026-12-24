// linkart.cc – see linkart.h.
// SPDX-License-Identifier: MIT
#include "ui/linkart/linkart.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QPen>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QString>
#include <Qt>

#include "qtui/theme.h"
#include "routing/routing.h"

namespace gps::ui {
namespace {

constexpr double kLine = 2;
constexpr double kChosen = 3;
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

}  // namespace

void DrawLink(QPainter& p, const routing::Way& way, const LinkFace& face) {
  const qtui::Colors& c = qtui::Current();
  QPen pen(face.chosen || face.drawn ? c.accent
           : face.live               ? c.live
                                     : c.link,
           face.chosen ? kChosen : kLine);
  pen.setJoinStyle(Qt::RoundJoin);
  pen.setCapStyle(Qt::FlatCap);
  if (face.live || face.drawn) {
    pen.setDashPattern({4, 2});  // in the line's width
    pen.setDashOffset(-face.passed / pen.widthF());
  }
  QPolygonF line;
  for (const routing::Point& at : way) line << PointOf(at);
  p.setRenderHint(QPainter::Antialiasing);
  p.setPen(pen);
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
