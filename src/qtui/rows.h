// rows.h – a list's rows: an icon, what it is, and under it a word on it.
// Secret: how such a row looks (bold over muted, the icon on its square,
// NVIDIA's mark, lit under the mouse), and the head of a group of them, which
// opens and closes.
// SPDX-License-Identifier: MIT
#ifndef GPS_QTUI_ROWS_H_
#define GPS_QTUI_ROWS_H_

#include <optional>

#include <QListWidget>
#include <QListWidgetItem>
#include <QObject>
#include <QPainter>
#include <QSize>
#include <QString>
#include <QStyleOptionViewItem>
#include <QStyledItemDelegate>

#include "qtui/icons.h"

class QModelIndex;

namespace gps::qtui {

struct RowText {
  QString first, second;
  std::optional<Icon> icon = std::nullopt;
  Ink ink = Ink::kMuted;  // the icon's
  bool nvidia = false;    // its mark, on the right
  QString end = {};       // at the right, small: keys
};
// Not in a list yet: who adds it to one gives it away.
QListWidgetItem* MakeRow(const RowText& text);
QListWidgetItem* MakeHead(const QString& title, bool open);  // of a group
bool IsHead(const QListWidgetItem& item);
// The list draws its items as rows, from side to side.
void UseRows(QListWidget& list);

// The delegate UseRows gives a list.
class Row : public QStyledItemDelegate {
 public:
  using QStyledItemDelegate::QStyledItemDelegate;
  QSize sizeHint(const QStyleOptionViewItem& option,
                 const QModelIndex& index) const override;
  void paint(QPainter* p, const QStyleOptionViewItem& option,
             const QModelIndex& index) const override;
};

}  // namespace gps::qtui

#endif  // GPS_QTUI_ROWS_H_
