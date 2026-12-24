// words.h – text in a window, as the studio writes it.
// Secret: how a heading and a paragraph look and wrap, and that a person's own
// text is never read as HTML.
// SPDX-License-Identifier: MIT
#ifndef GPS_QTUI_WORDS_H_
#define GPS_QTUI_WORDS_H_

#include <string>

#include <QDateTime>
#include <QLabel>
#include <QString>

namespace gps::qtui {

inline QString Q(const std::string& text) {
  return QString::fromStdString(text);
}
// "Today 15:04", "Yesterday 09:12", "19 Dec 2026 15:04".
QString WhenText(const QDateTime& when, const QDateTime& now);
QLabel* Title(const QString& text);  // over a part of it: "AI CLIENTS"
QLabel* Words(const QString& text);  // it wraps, and can be copied

}  // namespace gps::qtui

#endif  // GPS_QTUI_WORDS_H_
