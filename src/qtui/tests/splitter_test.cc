// splitter_test.cc – a border drags its panes; held where another border
// meets it, it moves both.
// SPDX-License-Identifier: MIT
#include "qtui/splitter.h"

#include <cstdio>

#include <QApplication>
#include <QEvent>
#include <QHBoxLayout>
#include <QList>
#include <QMouseEvent>
#include <QPoint>
#include <QPointF>
#include <QSplitterHandle>
#include <QWidget>
#include <Qt>

#include "qtui/theme.h"
#include "testing/check.h"

namespace {

// A left button event at a global point, sent to the widget under it.
void Mouse(QEvent::Type type, QWidget* to, QPoint global) {
  const QPointF local = to->mapFromGlobal(global);
  QMouseEvent e(
      type, local, local, QPointF(global),
      type == QEvent::MouseButtonRelease ? Qt::LeftButton
      : type == QEvent::MouseMove        ? Qt::NoButton
                                         : Qt::LeftButton,
      type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
      Qt::NoModifier);
  QApplication::sendEvent(to, &e);
}

void Drag(QWidget* handle, QPoint from, QPoint to) {
  Mouse(QEvent::MouseButtonPress, handle, from);
  Mouse(QEvent::MouseMove, handle, (from + to) / 2);
  Mouse(QEvent::MouseMove, handle, to);
  Mouse(QEvent::MouseButtonRelease, handle, to);
}

}  // namespace

int main(int argc, char** argv) {
  using gps::qtui::Splitter;
  const QApplication app(argc, argv);
  gps::qtui::Apply(gps::qtui::Scheme::kDark);

  // A canvas over a drawer, an inspector beside them: a T where the drawer's
  // border meets the inspector's.
  QWidget window;
  auto* layout = new QHBoxLayout(&window);
  layout->setContentsMargins(0, 0, 0, 0);
  auto* outer = new Splitter(Qt::Horizontal);
  auto* inner = new Splitter(Qt::Vertical);
  inner->addWidget(new QWidget);
  inner->addWidget(new QWidget);
  outer->addWidget(inner);
  outer->addWidget(new QWidget);
  layout->addWidget(outer);
  window.resize(600, 400);
  window.show();
  QApplication::processEvents();
  outer->setSizes({400, 195});
  inner->setSizes({250, 145});
  QApplication::processEvents();

  std::puts("-- one border: its panes only");
  QSplitterHandle* across = inner->handle(1);  // the drawer's top
  QSplitterHandle* down = outer->handle(1);    // the inspector's left
  const QPoint middle = across->mapToGlobal(across->rect().center());
  Drag(across, middle, middle + QPoint(0, -50));
  GPS_CHECK_EQ(inner->sizes().front(), 200);
  GPS_CHECK_EQ(outer->sizes().front(), 400);

  std::puts("-- where they meet: both");
  const QPoint end =
      across->mapToGlobal(QPoint(across->width() - 1, across->height() / 2));
  Drag(across, end, end + QPoint(-60, 40));
  GPS_CHECK_EQ(inner->sizes().front(), 240);
  GPS_CHECK(outer->sizes().front() < 400);
  GPS_CHECK(outer->sizes().front() > 330);

  std::puts("-- from the other border, at the T");
  const int before = inner->sizes().front();
  const QPoint t = down->mapToGlobal(
      QPoint(down->width() / 2, across->mapTo(&window, QPoint(0, 2)).y()));
  Drag(down, t, t + QPoint(30, -20));
  GPS_CHECK(inner->sizes().front() < before);

  std::puts("-- the look follows the scheme");
  GPS_CHECK(!across->grab().isNull());
  gps::qtui::Apply(gps::qtui::Scheme::kLight);
  QApplication::processEvents();
  GPS_CHECK(!down->grab().isNull());
  return gps::testing::Finish("splitter_test");
}
