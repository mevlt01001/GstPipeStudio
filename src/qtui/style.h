// style.h – the small shapes Qt draws by itself, drawn as the studio's icons.
// Secret: which of Qt's primitives those are (arrows, ticks, boxes to tick, the
// box of a choice) and how big they are. The rest of the look is qtui.theme's
// style sheet; that cannot draw an arrow without a file.
// SPDX-License-Identifier: MIT
#ifndef GPS_QTUI_STYLE_H_
#define GPS_QTUI_STYLE_H_

#include <QPainter>
#include <QProxyStyle>
#include <QRect>
#include <QSize>
#include <QStyle>
#include <QStyleOption>
#include <QStyleOptionComplex>
#include <QWidget>

namespace gps::qtui {

class Style : public QProxyStyle {
 public:
  Style();
  void drawPrimitive(PrimitiveElement element, const QStyleOption* option,
                     QPainter* painter, const QWidget* widget) const override;
  void drawComplexControl(ComplexControl control,
                          const QStyleOptionComplex* option, QPainter* painter,
                          const QWidget* widget) const override;
  QRect subControlRect(ComplexControl control,
                       const QStyleOptionComplex* option, SubControl part,
                       const QWidget* widget) const override;
  QSize sizeFromContents(ContentsType type, const QStyleOption* option,
                         const QSize& contents,
                         const QWidget* widget) const override;
  int styleHint(StyleHint hint, const QStyleOption* option,
                const QWidget* widget,
                QStyleHintReturn* returned) const override;
  int pixelMetric(PixelMetric metric, const QStyleOption* option,
                  const QWidget* widget) const override;
};

}  // namespace gps::qtui

#endif  // GPS_QTUI_STYLE_H_
