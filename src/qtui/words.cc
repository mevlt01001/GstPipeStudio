// words.cc – see words.h.
// SPDX-License-Identifier: MIT
#include "qtui/words.h"

#include <QDate>
#include <QDateTime>
#include <QLabel>
#include <QLocale>
#include <QString>
#include <Qt>

namespace gps::qtui {

QLabel* Title(const QString& text) {
  auto* title = new QLabel(text);
  title->setObjectName("PaneTitle");
  return title;
}

QLabel* Words(const QString& text) {
  auto* words = new QLabel(text);
  words->setWordWrap(true);
  words->setTextFormat(Qt::PlainText);
  words->setTextInteractionFlags(Qt::TextSelectableByMouse);
  return words;
}

QString WhenText(const QDateTime& when, const QDateTime& now) {
  const QDate day = when.date();
  const QString time = when.toString("HH:mm");
  if (day == now.date()) return "Today " + time;
  if (day == now.date().addDays(-1)) return "Yesterday " + time;
  return QLocale(QLocale::English).toString(day, "d MMM yyyy") + " " + time;
}

}  // namespace gps::qtui
