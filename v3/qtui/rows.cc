// rows.cc – see rows.h.
// SPDX-License-Identifier: MIT
#include "qtui/rows.h"

#include <QColor>
#include <QFont>
#include <QFontMetrics>
#include <QListWidget>
#include <QListWidgetItem>
#include <QModelIndex>
#include <QPainter>
#include <QPointF>
#include <QRect>
#include <QSize>
#include <QString>
#include <QStyle>
#include <QStyleOptionViewItem>
#include <QVariant>
#include <Qt>

#include "qtui/theme.h"

namespace gps::qtui {
namespace {

// Far from the roles a list keeps its own things under (Qt::UserRole ...).
constexpr int kSecondRole = Qt::UserRole + 100;
constexpr int kAccentRole = kSecondRole + 1;
constexpr int kNvidiaRole = kSecondRole + 2;

}  // namespace

QListWidgetItem* MakeRow(const RowText& text) {
  auto* item = new QListWidgetItem(text.first);
  item->setData(kSecondRole, text.second);
  item->setData(kAccentRole, text.accent);
  item->setData(kNvidiaRole, text.nvidia);
  return item;
}

void UseRows(QListWidget& list) { list.setItemDelegate(new Row(&list)); }

QSize Row::sizeHint(const QStyleOptionViewItem& option,
                    const QModelIndex& /*index*/) const {
  return {option.rect.width(), QFontMetrics(option.font).height() * 2 + 10};
}

void Row::paint(QPainter* p, const QStyleOptionViewItem& option,
                const QModelIndex& index) const {
  const Colors& c = Current();
  p->save();
  p->setRenderHint(QPainter::Antialiasing);
  const QRect r = option.rect.adjusted(2, 1, -2, -1);
  if (option.state & QStyle::State_Selected) {
    p->setPen(Qt::NoPen);
    p->setBrush(c.accent_soft);
    p->drawRoundedRect(r, 5, 5);
  } else if (option.state & QStyle::State_MouseOver) {
    p->setPen(Qt::NoPen);
    p->setBrush(c.raised);
    p->drawRoundedRect(r, 5, 5);
  }
  const bool nvidia = index.data(kNvidiaRole).toBool();
  const QRect text = r.adjusted(8, 4, nvidia ? -22 : -8, -4);
  QFont name = option.font;
  name.setBold(true);
  p->setFont(name);
  p->setPen(index.data(kAccentRole).toBool() ? c.accent : c.text);
  const QFontMetrics fm(name);
  p->drawText(text.left(), text.top() + fm.ascent(),
              fm.elidedText(index.data(Qt::DisplayRole).toString(),
                            Qt::ElideRight, text.width()));
  p->setFont(option.font);
  p->setPen(c.muted);
  const QFontMetrics small(option.font);
  p->drawText(text.left(), text.top() + fm.height() + small.ascent(),
              small.elidedText(index.data(kSecondRole).toString(),
                               Qt::ElideRight, text.width()));
  if (nvidia) {
    p->setPen(Qt::NoPen);
    p->setBrush(c.nvidia);
    p->drawEllipse(QPointF(r.right() - 12, r.center().y()), 4, 4);
  }
  p->restore();
}

}  // namespace gps::qtui
