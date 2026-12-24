// style.cc – see style.h.
// SPDX-License-Identifier: MIT
#include "qtui/style.h"

#include <QBrush>
#include <QColor>
#include <QPainter>
#include <QPen>
#include <QPointF>
#include <QProxyStyle>
#include <QRectF>
#include <QStyle>
#include <QStyleOption>
#include <QWidget>
#include <Qt>

#include "qtui/icons.h"
#include "qtui/theme.h"

namespace gps::qtui {
namespace {

constexpr int kBox = 16;          // to tick
constexpr double kSign = 14;      // an arrow, a tick
constexpr int kFieldHeight = 28;  // a choice, as the sheet's line to type in
constexpr double kFieldRadius = 7;
constexpr int kFieldSide = 6;  // its words, further from the edge than Qt's
constexpr double kArrow = 24;  // its room at the end

void Sign(QPainter& p, Icon icon, const QRectF& in, const QColor& color) {
  QRectF at(0, 0, kSign, kSign);
  at.moveCenter(in.center());
  DrawIcon(p, icon, at, color);
}

void Box(QPainter& p, const QStyleOption& option, bool round) {
  const Colors& c = Current();
  const bool on = option.state.testFlag(QStyle::State_Enabled);
  const bool ticked = option.state.testFlag(QStyle::State_On);
  const bool over = option.state.testFlag(QStyle::State_MouseOver) ||
                    option.state.testFlag(QStyle::State_HasFocus);
  const QRectF box = QRectF(option.rect).adjusted(0.5, 0.5, -0.5, -0.5);
  const double radius = round ? box.width() / 2 : 4;
  p.save();
  p.setRenderHint(QPainter::Antialiasing);
  p.setPen(QPen(!on ? c.line : ticked || over ? c.accent : c.line_strong));
  p.setBrush(ticked && on ? c.accent : c.background);
  p.drawRoundedRect(box, radius, radius);
  const QColor mark = on ? c.on_accent : c.disabled;
  if (ticked && round) {
    p.setPen(Qt::NoPen);
    p.setBrush(mark);
    p.drawEllipse(box.center(), 3, 3);
  } else if (ticked) {
    Sign(p, Icon::kCheck, box, mark);
  }
  p.restore();
}

}  // namespace

Style::Style() : QProxyStyle("Fusion") {}

void Style::drawPrimitive(PrimitiveElement element, const QStyleOption* option,
                          QPainter* painter, const QWidget* widget) const {
  const Colors& c = Current();
  const QColor ink =
      option->state.testFlag(QStyle::State_Enabled) ? c.muted : c.disabled;
  switch (element) {
    case PE_IndicatorArrowDown:
    case PE_IndicatorSpinDown:
      Sign(*painter, Icon::kDown, option->rect, ink);
      return;
    case PE_IndicatorArrowUp:
    case PE_IndicatorSpinUp:
      Sign(*painter, Icon::kUp, option->rect, ink);
      return;
    case PE_IndicatorArrowRight:
      Sign(*painter, Icon::kRight, option->rect, ink);
      return;
    case PE_IndicatorMenuCheckMark:
      if (option->state.testFlag(QStyle::State_On)) {
        Sign(*painter, Icon::kCheck, option->rect, c.accent);
      }
      return;
    case PE_IndicatorCheckBox:
    case PE_IndicatorItemViewItemCheck:
      Box(*painter, *option, false);
      return;
    case PE_IndicatorRadioButton:
      Box(*painter, *option, true);
      return;
    default:
      QProxyStyle::drawPrimitive(element, option, painter, widget);
      return;
  }
}

void Style::drawComplexControl(ComplexControl control,
                               const QStyleOptionComplex* option,
                               QPainter* painter, const QWidget* widget) const {
  if (control != CC_ComboBox) {
    QProxyStyle::drawComplexControl(control, option, painter, widget);
    return;
  }
  const Colors& c = Current();
  const auto is = [option](QStyle::StateFlag state) {
    return option->state.testFlag(state);
  };
  const bool on = is(QStyle::State_Enabled);
  const bool marked = is(QStyle::State_HasFocus) ||
                      (widget && widget->property("changed").toBool());
  const QRectF box = QRectF(option->rect).adjusted(0.5, 0.5, -0.5, -0.5);
  painter->save();
  painter->setRenderHint(QPainter::Antialiasing);
  painter->setPen(!on                           ? c.line
                  : marked                      ? c.accent
                  : is(QStyle::State_MouseOver) ? c.line_strong
                                                : c.outline);
  painter->setBrush(c.background);
  painter->drawRoundedRect(box, kFieldRadius, kFieldRadius);
  Sign(*painter, Icon::kDown,
       QRectF(box.right() - kArrow, box.top(), kArrow, box.height()),
       on ? c.muted : c.disabled);
  painter->restore();
}

QRect Style::subControlRect(ComplexControl control,
                            const QStyleOptionComplex* option, SubControl part,
                            const QWidget* widget) const {
  const QRect rect = QProxyStyle::subControlRect(control, option, part, widget);
  const bool words = control == CC_ComboBox && part == SC_ComboBoxEditField;
  return words ? rect.adjusted(kFieldSide, 0, 0, 0) : rect;
}

QSize Style::sizeFromContents(ContentsType type, const QStyleOption* option,
                              const QSize& contents,
                              const QWidget* widget) const {
  QSize size = QProxyStyle::sizeFromContents(type, option, contents, widget);
  if (type == CT_ComboBox) {
    size = QSize(size.width() + kFieldSide, kFieldHeight);
  }
  return size;
}

int Style::styleHint(StyleHint hint, const QStyleOption* option,
                     const QWidget* widget, QStyleHintReturn* returned) const {
  if (hint == SH_DialogButtonBox_ButtonsHaveIcons) return 0;  // words do
  return QProxyStyle::styleHint(hint, option, widget, returned);
}

int Style::pixelMetric(PixelMetric metric, const QStyleOption* option,
                       const QWidget* widget) const {
  switch (metric) {
    case PM_IndicatorWidth:
    case PM_IndicatorHeight:
    case PM_ExclusiveIndicatorWidth:
    case PM_ExclusiveIndicatorHeight:
      return kBox;
    default:
      return QProxyStyle::pixelMetric(metric, option, widget);
  }
}

}  // namespace gps::qtui
