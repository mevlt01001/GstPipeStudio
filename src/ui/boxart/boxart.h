// boxart.h – how a box of a pipeline looks.
// Secret: its measures (as wide as its words, in steps, so that boxes below one
// another often have one width), what is written where, and how it says that it
// is chosen, how fast it works, that it is the slowest or has a problem.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_BOXART_BOXART_H_
#define GPS_UI_BOXART_BOXART_H_

#include <optional>
#include <string>
#include <vector>

#include <QPainter>
#include <QPointF>
#include <QRectF>
#include <QSizeF>

#include "doc/pace/pace.h"
#include "ui/look/look.h"

namespace gps::ui {

struct PadRow {
  std::string name;
  bool is_src = false;
  bool many = false;  // each link gets a pad of its own
  bool free = false;  // a src pad that leads nowhere: a "+" stands beside it
};

enum class Mark { kNone, kSlowest, kProblem };

struct BoxFace {
  std::string name;
  std::string what;  // its factory, or "template camera"
  Look look = {};
  bool nvidia = false;
  std::vector<PadRow> pads = {};
  std::optional<doc::Pace> pace = {};  // a line more, while it runs
  Mark mark = Mark::kNone;
  bool chosen = false;
};

struct BoxShape {  // from its upper left corner
  QSizeF size;
  std::vector<QPointF> dots;  // one for each of its pads
  QRectF pace;                // what changes while it runs
  QRectF reach;               // all that is drawn, round the box too
};
BoxShape ShapeOf(const BoxFace& face);
QPointF PlusAt(QPointF dot);          // the middle of a free pad's "+"
inline constexpr double kPlus = 7.5;  // its radius

void DrawBox(QPainter& painter, const BoxFace& face, const BoxShape& shape);

}  // namespace gps::ui

#endif  // GPS_UI_BOXART_BOXART_H_
