// scale_test.cc – qtui.scale: a window that is open keeps its size on the
// screen, and what is in it is drawn larger or smaller, there and back.
// SPDX-License-Identifier: MIT
#include "qtui/scale.h"

#include <cstdio>

#include <QApplication>
#include <QLabel>
#include <QSize>
#include <QVBoxLayout>
#include <QWidget>

#include "testing/check.h"

int main(int argc, char** argv) {
  using gps::qtui::Scale;
  using gps::qtui::ScaleFrom;
  using gps::qtui::SetScale;
  const QApplication app(argc, argv);

  std::puts("-- the sizes");
  GPS_CHECK_EQ(ScaleFrom(100, 1), 110);
  GPS_CHECK_EQ(ScaleFrom(100, -1), 90);
  GPS_CHECK_EQ(ScaleFrom(200, 1), 200);
  GPS_CHECK_EQ(ScaleFrom(80, -3), 80);
  GPS_CHECK_EQ(ScaleFrom(123, 0), 125);

  std::puts("-- a window that is open");
  QWidget window;
  auto* layout = new QVBoxLayout(&window);
  auto* label = new QLabel("words");
  layout->addWidget(label);
  window.resize(600, 400);
  window.show();
  QApplication::processEvents();
  const QSize on_screen = window.size() * window.devicePixelRatio();
  SetScale(200);
  QApplication::processEvents();
  GPS_CHECK_EQ(Scale(), 200);
  GPS_CHECK(window.devicePixelRatio() == 2);
  GPS_CHECK(window.size() * 2 == on_screen);
  GPS_CHECK(label->width() < window.width());
  GPS_CHECK(label->grab().width() == label->width() * 2);

  std::puts("-- one that comes later");
  QWidget later;
  later.show();
  GPS_CHECK(later.devicePixelRatio() == 2);

  std::puts("-- and back; what is no size is the nearest one");
  SetScale(101);
  QApplication::processEvents();
  GPS_CHECK_EQ(Scale(), 100);
  GPS_CHECK(window.size() == on_screen && window.devicePixelRatio() == 1);
  return gps::testing::Finish("scale_test");
}
