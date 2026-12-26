// icons_test.cc – every icon draws within its square, in the colour of its
// button's state and of the scheme at hand. Saves them all to $GPS_SHOTS.
// SPDX-License-Identifier: MIT
#include "qtui/icons.h"

#include <cstdio>
#include <cstdlib>

#include <QApplication>
#include <QColor>
#include <QDir>
#include <QIcon>
#include <QImage>
#include <QPainter>
#include <QRectF>
#include <QSize>
#include <QString>
#include <Qt>

#include "qtui/theme.h"
#include "testing/check.h"

using gps::qtui::Icon;

namespace {

constexpr int kIcons = static_cast<int>(Icon::kTemplate) + 1;

// How many of a picture's points are drawn, and whether all are of one colour.
int Drawn(const QImage& image, const QColor& color) {
  int drawn = 0;
  for (int y = 0; y < image.height(); ++y) {
    for (int x = 0; x < image.width(); ++x) {
      const QColor at = image.pixelColor(x, y);
      if (at.alpha() < 250) continue;  // an edge
      ++drawn;
      if (at.rgb() != color.rgb()) return -1;
    }
  }
  return drawn;
}

QImage Shown(Icon icon, QIcon::Mode mode, QIcon::State state) {
  return gps::qtui::IconOf(icon, gps::qtui::Ink::kMuted)
      .pixmap(QSize(36, 36), mode, state)
      .toImage();
}

}  // namespace

int main(int argc, char** argv) {
  const QApplication app(argc, argv);
  using gps::qtui::Scheme;
  for (const Scheme scheme : {Scheme::kDark, Scheme::kLight}) {
    gps::qtui::Apply(scheme);
    const gps::qtui::Colors& c = gps::qtui::Current();
    const QIcon mark = gps::qtui::Mark();
    const QImage tile = mark.pixmap(128, 128).toImage();
    GPS_CHECK(!tile.isNull());
    GPS_CHECK(tile.pixelColor(0, 0).alpha() == 0);
    GPS_CHECK(tile.pixelColor(64, 64) == QColor("#7ab600"));
    GPS_CHECK(tile.pixelColor(98, 80) == tile.pixelColor(64, 64));
    GPS_CHECK(tile.pixelColor(25, 64) == QColor("#ededed"));
    QImage all(kIcons * 48, 48, QImage::Format_ARGB32_Premultiplied);
    all.fill(c.panel);
    QPainter painter(&all);
    for (int i = 0; i < kIcons; ++i) {
      const auto icon = static_cast<Icon>(i);
      const QRectF box = gps::qtui::PathOf(icon).boundingRect();
      GPS_CHECK(box.width() >= 4 && box.left() >= 1 && box.right() <= 17 &&
                box.top() >= 1 && box.bottom() <= 17);
      GPS_CHECK(Drawn(Shown(icon, QIcon::Normal, QIcon::Off), c.muted) > 9);
      GPS_CHECK(Drawn(Shown(icon, QIcon::Disabled, QIcon::Off), c.disabled) >
                9);
      GPS_CHECK(Drawn(Shown(icon, QIcon::Normal, QIcon::On), c.accent) > 9);
      gps::qtui::DrawIcon(painter, icon, QRectF(i * 48 + 6, 6, 36, 36), c.text);
    }
    painter.end();
    if (const char* folder = std::getenv("GPS_SHOTS")) {
      QDir().mkpath(folder);
      all.save(QString("%1/icons-%2.png")
                   .arg(folder, scheme == Scheme::kDark ? "dark" : "light"));
    }
  }
  return gps::testing::Finish("icons_test");
}
