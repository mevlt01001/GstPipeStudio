// colors.h – the studio's colours by role.
// Secret: the values of the two schemes, dark and light.
// SPDX-License-Identifier: MIT
#ifndef GPS_COLORS_COLORS_H_
#define GPS_COLORS_COLORS_H_

namespace gps::colors {

// Color: the kind of colour a painter takes.
template <typename Color>
struct Roles {
  Color background;  // the canvas
  Color panel;       // bars, panes, a box
  Color raised;      // a field, a pop-up
  Color box;         // the notes under a box
  Color line;
  Color outline;  // the edge of a box, a field, a button
  Color line_strong;
  Color text;
  Color muted;
  Color disabled;
  Color accent;  // designing: the selection, a pad, the focus
  Color accent_hover;
  Color accent_soft;  // under a chosen item
  Color on_accent;
  Color run;  // the Run button
  Color on_run;
  Color live;  // playing: the status, a rate, a flowing link
  Color error;
  Color warning;
  Color warning_soft;  // under words that warn
  Color grid;
  Color element_header;
  Color template_header;
  Color link;  // a link while nothing runs
  Color selection;
  Color nvidia;  // the mark of an NVIDIA element
  Color sink;    // where a pipeline ends
  Color codec;   // what opens or compresses
  // A script's and C++'s words, in an editor.
  Color code_keyword;
  Color code_text;
  Color code_number;
  Color code_name;  // a property's
  Color note;       // a note's paper, and its ink
  Color note_ink;

  // The same roles in another kind of colour.
  template <typename Convert>
  auto As(Convert convert) const {
    return Roles<decltype(convert(background))>{
        .background = convert(background),
        .panel = convert(panel),
        .raised = convert(raised),
        .box = convert(box),
        .line = convert(line),
        .outline = convert(outline),
        .line_strong = convert(line_strong),
        .text = convert(text),
        .muted = convert(muted),
        .disabled = convert(disabled),
        .accent = convert(accent),
        .accent_hover = convert(accent_hover),
        .accent_soft = convert(accent_soft),
        .on_accent = convert(on_accent),
        .run = convert(run),
        .on_run = convert(on_run),
        .live = convert(live),
        .error = convert(error),
        .warning = convert(warning),
        .warning_soft = convert(warning_soft),
        .grid = convert(grid),
        .element_header = convert(element_header),
        .template_header = convert(template_header),
        .link = convert(link),
        .selection = convert(selection),
        .nvidia = convert(nvidia),
        .sink = convert(sink),
        .codec = convert(codec),
        .code_keyword = convert(code_keyword),
        .code_text = convert(code_text),
        .code_number = convert(code_number),
        .code_name = convert(code_name),
        .note = convert(note),
        .note_ink = convert(note_ink),
    };
  }
};

// Each as "#rrggbb".
const Roles<const char*>& Dark();
const Roles<const char*>& Light();

}  // namespace gps::colors

#endif  // GPS_COLORS_COLORS_H_
