// letters.h – how wide a text gets on a computer whose fonts are not known.
// Secret: the widths, each letter's widest among the common sans fonts.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_PICTURE_LETTERS_H_
#define GPS_DOC_PICTURE_LETTERS_H_

#include <string>
#include <string_view>

namespace gps::doc {

struct Font {
  double size;  // in pixels
  bool bold = false;
};

// A text as it can be drawn: a control letter is a space, and bytes that are no
// letter are U+FFFD. The functions below take such a text.
std::string Drawable(std::string_view text);
double WidthOf(std::string_view text, Font font);
// The text, without its middle when it is wider than room: "/home/a…/b.mp4".
std::string Fitted(const std::string& text, double room, Font font);

}  // namespace gps::doc

#endif  // GPS_DOC_PICTURE_LETTERS_H_
