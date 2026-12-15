// cppliteral.h – a text as it is written in C++ code.
// Secret (C55): how any byte is written inside a C++ string literal.
#pragma once

#include <string>

namespace gps {

std::string cppLiteral(
    const std::string& text);  // "text", quotes included; a NUL byte cannot
                               // come back out of it

}  // namespace gps
