// splitter.h – panes whose borders are dragged: lit while held, and where two
// borders meet, both move at once.
// Secret (C17, with theme.h): how a border looks, hears the mouse and finds
// the other border at a meeting point (Qt's QSplitterHandle, asked where the
// mouse is).
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_QTUI_SPLITTER_H_
#define GPS_V3_QTUI_SPLITTER_H_

#include <QSplitter>
#include <Qt>

class QSplitterHandle;
class QWidget;

namespace gps::qtui {

// A QSplitter whose borders are drawn by the scheme: a hairline, lit in the
// accent while the mouse is on it or it is held. Pressed where another
// Splitter's border of the other direction meets it (a corner, a T), it
// moves that border too, and lights it.
class Splitter : public QSplitter {
 public:
  explicit Splitter(Qt::Orientation orientation, QWidget* parent = nullptr);

  // The border at index (1 is the first) to pos, in this splitter's
  // coordinates; what a meeting border is asked.
  void MoveBorder(int index, int pos) { moveSplitter(pos, index); }

 protected:
  QSplitterHandle* createHandle() override;
};

}  // namespace gps::qtui

#endif  // GPS_V3_QTUI_SPLITTER_H_
