// utf8.cc – see utf8.h.
// SPDX-License-Identifier: MIT
#include "utf8/utf8.h"

#include <cstddef>
#include <string_view>

namespace gps::utf8 {

Letter LetterAt(std::string_view text, std::size_t at) {
  const auto byte = [&](std::size_t i) {
    return static_cast<unsigned char>(text[at + i]);
  };
  const unsigned char c = byte(0);
  if (c < 0x80) return {1, c};
  const std::size_t size = (c >= 0xC2 && c <= 0xDF)   ? 2
                           : (c >= 0xE0 && c <= 0xEF) ? 3
                           : (c >= 0xF0 && c <= 0xF4) ? 4
                                                      : 0;
  if (size == 0 || at + size > text.size()) return {};
  char32_t code = c & (0xFF >> (size + 1));
  for (std::size_t i = 1; i < size; ++i) {
    if ((byte(i) & 0xC0) != 0x80) return {};
    code = (code << 6) | (byte(i) & 0x3F);
  }
  const bool longer_than_needed =
      (size == 3 && code < 0x800) || (size == 4 && code < 0x10000);
  const bool surrogate = code >= 0xD800 && code <= 0xDFFF;
  if (longer_than_needed || surrogate || code > 0x10FFFF) return {};
  return {size, code};
}

}  // namespace gps::utf8
