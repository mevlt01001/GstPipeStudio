// theme.h – the studio's colours and fonts, put on the whole application.
// Secret (C17, with background.h): the two schemes, dark and light (GStreamer
// blue designs, NVIDIA green runs; docs/v3/step9-ui.md), which one the system
// wants, and how Qt is told (the Fusion style and one palette).
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_QTUI_THEME_H_
#define GPS_V3_QTUI_THEME_H_

#include <optional>
#include <string>
#include <string_view>

#include <QColor>
#include <QFont>

class QEvent;

namespace gps::qtui {

// The colours by role; screens and painters take them from Current(), never
// a value of their own. A screen that keeps one draws again when its
// changeEvent IsSchemeChange.
struct Colors {
  QColor background;  // the canvas
  QColor panel;       // bars, panes, a box
  QColor raised;      // a field, a pop-up
  QColor box;         // the notes under a box
  QColor line;
  QColor line_strong;
  QColor text;
  QColor muted;
  QColor disabled;
  QColor accent;  // designing: the selection, a pad, the focus
  QColor accent_hover;
  QColor accent_soft;  // under a chosen item
  QColor on_accent;
  QColor run;  // the Run button
  QColor on_run;
  QColor live;  // playing: the status, a rate, a flowing link
  QColor error;
  QColor warning;
  QColor grid;
  QColor element_header;
  QColor template_header;
  QColor link;  // a link while nothing runs
  QColor selection;
  QColor nvidia;  // the mark of an NVIDIA element
  // A script's and C++'s words, in an editor.
  QColor code_keyword;
  QColor code_text;
  QColor code_number;
  QColor code_name;  // a property's
  QColor note;       // a note's paper, and its ink
  QColor note_ink;
};

// kSystem follows the desktop's light or dark, and changes with it.
enum class Scheme { kSystem, kDark, kLight };

const Colors& ColorsOf(Scheme scheme);   // kSystem: the one it is now
const Colors& Current();                 // of the scheme last applied
bool IsDark();                           // the colours of Current() are
std::string_view NameOf(Scheme scheme);  // "system", "dark", "light"
std::optional<Scheme> SchemeNamed(std::string_view name);

// A block's colour by its family (forge.script's: "Frame", "Math" …); white
// reads on each, in both schemes.
QColor FamilyColor(std::string_view family);
QColor SeriesColor(int index);  // a chart's lines (six, then again)
QFont UiFont(int point_size = 10);
QFont MonospaceFont(int point_size = 9);

// The style, the palette and the font of every window from now on; once the
// QApplication exists. Every widget hears of it: IsSchemeChange.
void Apply(Scheme scheme = Scheme::kSystem);

// Whether a widget's changeEvent tells of a new scheme: Qt says so in one of
// two ways, by the widget's palette or by the application's.
bool IsSchemeChange(const QEvent& event);

}  // namespace gps::qtui

#endif  // GPS_V3_QTUI_THEME_H_
