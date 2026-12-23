// rows.h – a list's row of two lines: what it is, and under it a word on it.
// Secret (C17): how such a row is drawn: bold over muted, the accent's colour,
// NVIDIA's mark.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_QTUI_ROWS_H_
#define GPS_V3_QTUI_ROWS_H_

#include <QListWidget>
#include <QListWidgetItem>
#include <QObject>
#include <QPainter>
#include <QSize>
#include <QString>
#include <QStyleOptionViewItem>
#include <QStyledItemDelegate>

class QModelIndex;

namespace gps::qtui {

struct RowText {
  QString first, second;
  bool accent = false;  // the first line in the accent's colour
  bool nvidia = false;  // its mark, on the right
};
// Not in a list yet: who adds it to one gives it away.
QListWidgetItem* MakeRow(const RowText& text);
void UseRows(QListWidget& list);  // the list draws its items as rows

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

#endif  // GPS_V3_QTUI_ROWS_H_
