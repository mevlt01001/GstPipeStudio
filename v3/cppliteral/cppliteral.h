// cppliteral.h – a text as it is written in C++ code.
// Secret (C55): how any byte is written inside a C++ string literal.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_CPPLITERAL_CPPLITERAL_H_
#define GPS_V3_CPPLITERAL_CPPLITERAL_H_

#include <string>

namespace gps {

std::string cppLiteral(
    const std::string& text);  // "text", quotes included; a NUL byte cannot
                               // come back out of it

}  // namespace gps

#endif  // GPS_V3_CPPLITERAL_CPPLITERAL_H_
