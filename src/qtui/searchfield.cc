// searchfield.cc – see searchfield.h.
// SPDX-License-Identifier: MIT
#include "qtui/searchfield.h"

#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLineEdit>
#include <QObject>
#include <QPaintEvent>
#include <QPainter>
#include <QPen>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QToolButton>
#include <QWidget>
#include <Qt>

#include "qtui/icons.h"
#include "qtui/theme.h"

namespace gps::qtui {
namespace {

constexpr int kHeight = 30;
constexpr double kRadius = 8;
constexpr double kSign = 16;
constexpr int kBeforeText = 32;

}  // namespace

SearchField::SearchField(const QString& placeholder, QWidget* parent)
    : QFrame(parent),
      layout_(new QHBoxLayout(this)),
      line_(new QLineEdit),
      clear_(new QToolButton) {
  setFixedHeight(kHeight);
  layout_->setContentsMargins(kBeforeText, 1, 5, 1);
  layout_->setSpacing(2);
  line_->setObjectName("SearchLine");  // no look of its own: qtui's sheet
  line_->setPlaceholderText(placeholder);
  line_->installEventFilter(this);
  setFocusProxy(line_);
  clear_->setObjectName("FieldButton");
  clear_->setIcon(IconOf(Icon::kClose, Ink::kMuted));
  clear_->setToolTip("Clear (Esc)");
  clear_->setFocusPolicy(Qt::NoFocus);
  clear_->hide();
  layout_->addWidget(line_, 1);
  layout_->addWidget(clear_);
  connect(clear_, &QToolButton::clicked, line_, &QLineEdit::clear);
  connect(line_, &QLineEdit::textChanged, this,
          [this](const QString& text) { clear_->setVisible(!text.isEmpty()); });
}

void SearchField::AddAtEnd(QWidget* button) { layout_->addWidget(button); }

void SearchField::paintEvent(QPaintEvent* /*event*/) {
  const Colors& c = Current();
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  p.setPen(QPen(line_->hasFocus() ? c.accent : c.outline, 1));
  p.setBrush(c.background);
  p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), kRadius,
                    kRadius);
  DrawIcon(p, Icon::kSearch,
           QRectF(QPointF(10, (height() - kSign) / 2), QSizeF(kSign, kSign)),
           c.muted);
}

bool SearchField::eventFilter(QObject* watched, QEvent* event) {
  if (event->type() == QEvent::FocusIn || event->type() == QEvent::FocusOut) {
    update();
  }
  const bool key = event->type() == QEvent::KeyPress ||
                   event->type() == QEvent::ShortcutOverride;
  if (key && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape &&
      !line_->text().isEmpty()) {
    if (event->type() == QEvent::KeyPress) line_->clear();
    event->accept();  // not the window's, nor a dialog's
    return true;
  }
  return QFrame::eventFilter(watched, event);
}

}  // namespace gps::qtui
