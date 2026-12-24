// utf8.h – the letters of a text.
// Secret: which bytes are one letter in UTF-8, and which are none.
// SPDX-License-Identifier: MIT
#ifndef GPS_UTF8_UTF8_H_
#define GPS_UTF8_UTF8_H_

#include <cstddef>
#include <string_view>

namespace gps::utf8 {

// What stands for bytes that are no letter: U+FFFD.
inline constexpr std::string_view kBroken = "\xEF\xBF\xBD";

struct Letter {
  std::size_t size = 0;  // its bytes; 0: no letter begins there
  char32_t code = 0;     // its number in Unicode
};
// at: before the text's end.
Letter LetterAt(std::string_view text, std::size_t at);

}  // namespace gps::utf8

#endif  // GPS_UTF8_UTF8_H_
