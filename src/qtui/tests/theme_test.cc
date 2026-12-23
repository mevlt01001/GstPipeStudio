// theme_test.cc – Apply puts a scheme's palette, the Fusion style, the font and
// the style sheet on the application, and every widget hears of a change.
// SPDX-License-Identifier: MIT
#include "qtui/theme.h"

#include <cstdio>

#include <QApplication>
#include <QEvent>
#include <QPalette>
#include <QWidget>

#include "testing/check.h"

namespace {

class Counter : public QWidget {
 public:
  int changes = 0;

 protected:
  void changeEvent(QEvent* event) override {
    if (gps::qtui::IsSchemeChange(*event)) ++changes;
    QWidget::changeEvent(event);
  }
};

}  // namespace

int main(int argc, char** argv) {
  using gps::qtui::Scheme;
  const QApplication app(argc, argv);
  Counter widget;
  gps::qtui::Apply(Scheme::kDark);
  const gps::qtui::Colors& dark = gps::qtui::ColorsOf(Scheme::kDark);
  QPalette palette = QApplication::palette();
  GPS_CHECK(palette.color(QPalette::Window) == dark.background);
  GPS_CHECK(palette.color(QPalette::Highlight) == dark.accent);
  GPS_CHECK(palette.color(QPalette::Disabled, QPalette::Text) == dark.disabled);
  GPS_CHECK(&gps::qtui::Current() == &dark);
  GPS_CHECK(gps::qtui::IsDark());
  GPS_CHECK(qApp->styleSheet().contains("QToolButton#Run"));
  GPS_CHECK(qApp->styleSheet().contains(dark.run.name()));
  GPS_CHECK_EQ(QApplication::font().family().toStdString(), "DejaVu Sans");

  std::puts("-- light: the palette and every widget");
  const int before = widget.changes;
  gps::qtui::Apply(Scheme::kLight);
  QApplication::processEvents();  // widgets hear of it in the event loop
  const gps::qtui::Colors& light = gps::qtui::ColorsOf(Scheme::kLight);
  palette = QApplication::palette();
  GPS_CHECK(palette.color(QPalette::Window) == light.background);
  GPS_CHECK(palette.color(QPalette::Text) == light.text);
  GPS_CHECK(!gps::qtui::IsDark());
  GPS_CHECK(widget.changes > before);
  GPS_CHECK(light.background != dark.background);
  GPS_CHECK(light.run == dark.run);  // NVIDIA's green fills Run on both

  std::puts("-- system: one of the two");
  gps::qtui::Apply(Scheme::kSystem);
  const gps::qtui::Colors& now = gps::qtui::Current();
  GPS_CHECK(&now == &dark || &now == &light);

  std::puts("-- names");
  for (const Scheme s : {Scheme::kSystem, Scheme::kDark, Scheme::kLight}) {
    GPS_CHECK(gps::qtui::SchemeNamed(gps::qtui::NameOf(s)) == s);
  }
  GPS_CHECK(!gps::qtui::SchemeNamed("blue"));
  return gps::testing::Finish("theme_test");
}
