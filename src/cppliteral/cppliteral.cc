// cppliteral.cc – see cppliteral.h.
// SPDX-License-Identifier: MIT
#include "cppliteral/cppliteral.h"

#include <string>

namespace gps {

std::string CppLiteral(const std::string& text) {
  std::string out = "\"";
  for (const char c : text) {
    const auto byte = static_cast<unsigned char>(c);
    if (byte < 32 || byte > 126) {  // three octal digits: the next character
                                    // cannot join the escape
      for (const int shift : {6, 3, 0}) {
        out += (shift == 6 ? "\\" : "") +
               std::string(1, static_cast<char>('0' + (byte >> shift & 7)));
      }
      continue;
    }
    if (c == '"' || c == '\\') out += '\\';
    out += c;
  }
  return out + '"';
}

}  // namespace gps
