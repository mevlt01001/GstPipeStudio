// identifier.h – the name a thing gets from the words a person typed.
// Secret (C72): how words become lowercase letters, digits and underscores.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_IDENTIFIER_IDENTIFIER_H_
#define GPS_V3_IDENTIFIER_IDENTIFIER_H_

#include <string>
#include <string_view>

namespace gps {

// "My Red Effect" → "my_red_effect", "Kırmızı" → "kirmizi"; `prefix` goes
// before one that would not begin with a letter: ("3d", "my_") → "my_3d".
// "" when nothing of the words can stand in a name.
std::string Identifier(std::string_view words, std::string_view prefix);

}  // namespace gps

#endif  // GPS_V3_IDENTIFIER_IDENTIFIER_H_
