// words.cc – see words.h.
// SPDX-License-Identifier: MIT
#include "qtui/words.h"

#include <QLabel>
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

}  // namespace gps::qtui
