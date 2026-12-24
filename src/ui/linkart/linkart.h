// linkart.h – how a link of a pipeline looks.
// Secret: its line, the dashes that go along it while something passes, how
// near it is touched, and where its words stand (above its longest level
// piece).
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_LINKART_LINKART_H_
#define GPS_UI_LINKART_LINKART_H_

#include <string>
#include <vector>

#include <QPainter>
#include <QPointF>
#include <QRectF>

#include "routing/routing.h"

namespace gps::ui {

struct LinkFace {
  bool chosen = false;
  bool refused = false;  // its two sides do not meet
  bool live = false;     // something passes
  double passed = 0;     // how far the dashes have gone
  bool drawn = false;    // it is being drawn: it leads nowhere yet
};

inline constexpr double kDashes = 12;  // passed by this, they look the same
void DrawLink(QPainter& painter, const routing::Way& way, const LinkFace& face);
// All of the line and nothing else: a thin rectangle for each piece of it.
std::vector<QRectF> PiecesOf(const routing::Way& way);
QRectF ReachOf(const routing::Way& way);  // round all of it
bool Touches(const routing::Way& way, QPointF point);

// Short lines, one below the other.
QRectF WordsAt(const routing::Way& way, const std::vector<std::string>& lines);
void DrawWords(QPainter& painter, const QRectF& at,
               const std::vector<std::string>& lines);

}  // namespace gps::ui

#endif  // GPS_UI_LINKART_LINKART_H_
