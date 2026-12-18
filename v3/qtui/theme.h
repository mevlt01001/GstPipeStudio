// theme.h – the studio's colours and fonts, put on the whole application.
// Secret (C17, with background.h): v2's dark scheme (gui/base/theme) and how
// Qt is told of it (the Fusion style and one palette).
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_QTUI_THEME_H_
#define GPS_V3_QTUI_THEME_H_

#include <QColor>
#include <QFont>

namespace gps::qtui {

// The colours by role; screens and painters take them from here, never a
// value of their own.
struct Colors {
  QColor background;
  QColor panel;
  QColor box;
  QColor line;
  QColor line_strong;
  QColor text;
  QColor muted;
  QColor disabled;
  QColor accent;
  QColor accent_hover;
  QColor on_accent;
  QColor live;
  QColor error;
  QColor warning;
  QColor grid;
  QColor element_header;
  QColor template_header;
  QColor link;
  QColor selection;
};

const Colors& Dark();
QColor SeriesColor(int index);  // a chart's lines (v2's six, then again)
QFont UiFont(int point_size = 10);
QFont MonospaceFont(int point_size = 9);

// The style, the palette and the font of every window from now on; once the
// QApplication exists.
void Apply();

}  // namespace gps::qtui

#endif  // GPS_V3_QTUI_THEME_H_
