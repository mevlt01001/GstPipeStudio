// letters.cc – see letters.h.
// SPDX-License-Identifier: MIT
#include "doc/picture/letters.h"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "utf8/utf8.h"

namespace gps::doc {
namespace {

// Hundredths of the font's size, from ' ' to '~': the widest of DejaVu Sans,
// Arial, Ubuntu and Inter.
using Widths = std::array<unsigned char, 95>;
constexpr Widths kPlain{32, 41, 46, 84, 64,  96, 78, 28, 40, 40, 50, 84, 32, 47,
                        32, 39, 64, 64, 64,  64, 65, 64, 64, 64, 64, 64, 34, 34,
                        84, 84, 84, 56, 102, 69, 69, 73, 78, 67, 62, 78, 76, 30,
                        55, 67, 57, 89, 76,  79, 67, 79, 73, 67, 65, 75, 69, 99,
                        69, 67, 69, 40, 39,  40, 84, 56, 50, 62, 64, 56, 64, 62,
                        39, 64, 64, 28, 28,  58, 28, 98, 64, 62, 64, 64, 42, 53,
                        41, 64, 60, 82, 60,  60, 55, 64, 34, 64, 84};
constexpr Widths kBold{
    35,  46, 53, 84, 70, 101, 88, 31,  46, 46, 57, 84, 38, 47,  38, 44,
    70,  70, 70, 70, 70, 70,  70, 70,  70, 70, 40, 40, 84, 84,  84, 62,
    104, 78, 77, 76, 84, 69,  69, 83,  84, 38, 57, 78, 64, 100, 84, 86,
    74,  86, 78, 73, 69, 82,  78, 111, 78, 73, 73, 46, 44, 46,  84, 56,
    50,  68, 72, 60, 72, 68,  44, 72,  72, 35, 35, 67, 35, 105, 72, 69,
    72,  72, 50, 60, 48, 72,  66, 93,  65, 66, 59, 72, 38, 72,  84};
constexpr int kOther = 125;  // every other alphabet's

constexpr std::string_view kCut = "…";

bool Control(char32_t code) {
  return code < 0x20 || (code >= 0x7F && code < 0xA0);
}

}  // namespace

std::string Drawable(std::string_view text) {
  std::string out;
  for (std::size_t i = 0; i < text.size();) {
    const auto [size, code] = utf8::LetterAt(text, i);
    // Unicode's last two of its first plane are no letters, and XML refuses
    // them.
    if (size == 0 || code == 0xFFFE || code == 0xFFFF) {
      out += utf8::kBroken;
      i += size == 0 ? 1 : size;
      continue;
    }
    if (Control(code)) {
      out += ' ';
    } else {
      out += text.substr(i, size);
    }
    i += size;
  }
  return out;
}

double WidthOf(std::string_view text, Font font) {
  int width = 0;
  for (std::size_t i = 0; i < text.size();) {
    const auto [size, code] = utf8::LetterAt(text, i);
    width += code >= ' ' && code <= '~'
                 ? (font.bold ? kBold : kPlain).at(code - ' ')
                 : kOther;
    i += size == 0 ? 1 : size;
  }
  return width * font.size / 100;
}

std::string Fitted(const std::string& text, double room, Font font) {
  if (WidthOf(text, font) <= room) return text;
  std::vector<std::string_view> letters;
  for (std::size_t i = 0; i < text.size(); i += letters.back().size()) {
    const std::size_t size = utf8::LetterAt(text, i).size;
    letters.push_back(std::string_view(text).substr(i, size == 0 ? 1 : size));
  }
  std::string front;
  std::string back;
  room -= WidthOf(kCut, font);
  std::size_t first = 0;
  std::size_t end = letters.size();
  while (first < end) {  // one from the front, one from the back
    const bool from_front = first <= letters.size() - end;
    const std::string_view next =
        from_front ? letters[first] : letters[end - 1];
    room -= WidthOf(next, font);
    if (room < 0) break;
    if (from_front) {
      front += next;
      ++first;
    } else {
      back.insert(0, next);
      --end;
    }
  }
  return front + std::string(kCut) + back;
}

}  // namespace gps::doc
