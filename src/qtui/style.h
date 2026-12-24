// style.h – the small shapes Qt draws by itself, drawn as the studio's icons.
// Secret: which of Qt's primitives those are (arrows, ticks, boxes to tick) and
// how big they are. Colours, borders and room are qtui.theme's style sheet.
// SPDX-License-Identifier: MIT
#ifndef GPS_QTUI_STYLE_H_
#define GPS_QTUI_STYLE_H_

#include <QPainter>
#include <QProxyStyle>
#include <QStyle>
#include <QStyleOption>
#include <QWidget>

namespace gps::qtui {

class Style : public QProxyStyle {
 public:
  Style();
  void drawPrimitive(PrimitiveElement element, const QStyleOption* option,
                     QPainter* painter, const QWidget* widget) const override;
  int pixelMetric(PixelMetric metric, const QStyleOption* option,
                  const QWidget* widget) const override;
};

}  // namespace gps::qtui

#endif  // GPS_QTUI_STYLE_H_
