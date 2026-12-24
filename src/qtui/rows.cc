// rows.cc – see rows.h.
// SPDX-License-Identifier: MIT
#include "qtui/rows.h"

#include <QAbstractItemView>
#include <QColor>
#include <QFont>
#include <QFontMetrics>
#include <QListWidget>
#include <QListWidgetItem>
#include <QModelIndex>
#include <QPainter>
#include <QPointF>
#include <QRect>
#include <QRectF>
#include <QSize>
#include <QString>
#include <QStyle>
#include <QStyleOptionViewItem>
#include <QVariant>
#include <Qt>

#include "qtui/icons.h"
#include "qtui/theme.h"

namespace gps::qtui {
namespace {

// Far from the roles a list keeps its own things under (Qt::UserRole ...).
constexpr int kSecondRole = Qt::UserRole + 100;
constexpr int kIconRole = kSecondRole + 1;  // none: there is none
constexpr int kInkRole = kSecondRole + 2;
constexpr int kNvidiaRole = kSecondRole + 3;
constexpr int kHeadRole = kSecondRole + 4;  // a head's: whether it is open

constexpr int kEndRole = kSecondRole + 5;

constexpr int kRowHeight = 38;
constexpr int kHeadHeight = 30;
constexpr int kSide = 14;
constexpr int kSquare = 26;
constexpr int kGap = 10;

QFont Bold(double points) {
  QFont font = UiFont(points);
  font.setWeight(QFont::DemiBold);
  return font;
}

void PaintHead(QPainter& p, const QRect& r, const QString& title, bool open,
               bool lit) {
  const Colors& c = Current();
  constexpr double kSign = 12;
  const double middle = r.bottom() - 11;
  DrawIcon(p, open ? Icon::kDown : Icon::kRight,
           QRectF(r.left() + kSide, middle - kSign / 2, kSign, kSign), c.muted);
  const QFont font = Bold(kSmallSize);
  const QFontMetrics metrics(font);
  const int x = r.left() + kSide + 18;
  p.setFont(font);
  p.setPen(lit ? c.text : c.muted);
  p.drawText(QPointF(x, middle + (metrics.ascent() - metrics.descent()) / 2.0),
             metrics.elidedText(title, Qt::ElideRight, r.right() - kSide - x));
}

}  // namespace

QListWidgetItem* MakeRow(const RowText& text) {
  auto* item = new QListWidgetItem(text.first);
  item->setData(kSecondRole, text.second);
  if (text.icon) item->setData(kIconRole, static_cast<int>(*text.icon));
  item->setData(kInkRole, static_cast<int>(text.ink));
  item->setData(kNvidiaRole, text.nvidia);
  item->setData(kEndRole, text.end);
  item->setData(Qt::AccessibleDescriptionRole, text.second);
  return item;
}

QListWidgetItem* MakeHead(const QString& title, bool open) {
  auto* item = new QListWidgetItem(title);
  item->setData(kHeadRole, open);
  item->setFlags(Qt::ItemIsEnabled);  // neither chosen nor dragged
  item->setData(Qt::AccessibleDescriptionRole, open ? "open" : "closed");
  return item;
}

bool IsHead(const QListWidgetItem& item) {
  return item.data(kHeadRole).isValid();
}

void UseRows(QListWidget& list) {
  list.setItemDelegate(new Row(&list));
  list.setMouseTracking(true);
  list.setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  list.setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
}

QSize Row::sizeHint(const QStyleOptionViewItem& option,
                    const QModelIndex& index) const {
  return {option.rect.width(),
          index.data(kHeadRole).isValid() ? kHeadHeight : kRowHeight};
}

void Row::paint(QPainter* p, const QStyleOptionViewItem& option,
                const QModelIndex& index) const {
  const Colors& c = Current();
  const QRect& r = option.rect;
  const QString first = index.data(Qt::DisplayRole).toString();
  p->save();
  p->setRenderHint(QPainter::Antialiasing);
  const bool over = option.state.testFlag(QStyle::State_MouseOver);
  if (const QVariant open = index.data(kHeadRole); open.isValid()) {
    const bool here = option.state.testFlag(QStyle::State_HasFocus);
    PaintHead(*p, r, first, open.toBool(), over || here);
    p->restore();
    return;
  }
  if (over || option.state.testFlag(QStyle::State_Selected)) {
    p->fillRect(r, c.accent_soft);
  }
  int x = r.left() + kSide;
  if (const QVariant icon = index.data(kIconRole); icon.isValid()) {
    DrawBadge(
        *p, static_cast<Icon>(icon.toInt()),
        static_cast<Ink>(index.data(kInkRole).toInt()),
        QRectF(x, r.top() + (r.height() - kSquare) / 2.0, kSquare, kSquare));
    x += kSquare + kGap;
  }
  int right = r.right() - kSide;
  if (index.data(kNvidiaRole).toBool()) {
    p->setPen(Qt::NoPen);
    p->setBrush(c.nvidia);
    p->drawEllipse(QPointF(right - 2, r.center().y() + 1), 3.5, 3.5);
    right -= 14;
  }
  const bool on = option.state.testFlag(QStyle::State_Enabled);
  if (const QString end = index.data(kEndRole).toString(); !end.isEmpty()) {
    const QFont font = UiFont(kWordsSize);
    const int wide = QFontMetrics(font).horizontalAdvance(end);
    p->setFont(font);
    p->setPen(on ? c.muted : c.disabled);
    p->drawText(QRect(right - wide, r.top(), wide + 2, r.height()),
                Qt::AlignVCenter, end);
    right -= wide + kGap;
  }
  const auto line = [&](const QFont& font, const QColor& color, int row,
                        const QString& text) {
    const QFontMetrics metrics(font);
    const double middle = r.top() + (r.height() / 2.0) + (row == 0 ? -8 : 8);
    p->setFont(font);
    p->setPen(on ? color : c.disabled);
    p->drawText(
        QPointF(x, middle + (metrics.ascent() - metrics.descent()) / 2.0),
        metrics.elidedText(text, Qt::ElideRight, right - x));
  };
  line(Bold(kNameSize), c.text, 0, first);
  line(UiFont(kWordsSize), c.muted, 1, index.data(kSecondRole).toString());
  p->restore();
}

}  // namespace gps::qtui
