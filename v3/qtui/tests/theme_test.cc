// theme_test.cc – Apply puts v2's dark palette, the Fusion style and the font
// on the application.
// SPDX-License-Identifier: MIT
#include "qtui/theme.h"

#include <QApplication>
#include <QPalette>
#include <QStyle>

#include "testing/check.h"

int main(int argc, char** argv) {
  const QApplication app(argc, argv);
  gps::qtui::Apply();
  const QPalette palette = QApplication::palette();
  GPS_CHECK(palette.color(QPalette::Window) == gps::qtui::Dark().background);
  GPS_CHECK(palette.color(QPalette::Highlight) == gps::qtui::Dark().accent);
  GPS_CHECK(palette.color(QPalette::Disabled, QPalette::Text) ==
            gps::qtui::Dark().disabled);
  GPS_CHECK_EQ(QApplication::style()->name().toStdString(), "fusion");
  GPS_CHECK_EQ(QApplication::font().family().toStdString(), "DejaVu Sans");
  return gps::testing::Finish("theme_test");
}
