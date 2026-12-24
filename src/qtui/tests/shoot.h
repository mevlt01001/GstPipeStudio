// shoot.h – a test's picture of what it drew, for a person to look at.
// SPDX-License-Identifier: MIT
#ifndef GPS_QTUI_TESTS_SHOOT_H_
#define GPS_QTUI_TESTS_SHOOT_H_

#include <QApplication>
#include <QDir>
#include <QString>
#include <QWidget>
#include <QtGlobal>

namespace gps::testing {

// Into $GPS_SHOTS as <name>.png; not set: none is made.
inline void Shoot(QWidget& widget, const QString& name) {
  QApplication::processEvents();  // the layout places new rows first
  const QString folder = qEnvironmentVariable("GPS_SHOTS");
  if (folder.isEmpty()) return;
  QDir().mkpath(folder);
  widget.grab().save(folder + "/" + name + ".png");
}

}  // namespace gps::testing

#endif  // GPS_QTUI_TESTS_SHOOT_H_
