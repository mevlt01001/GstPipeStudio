// literal.h – values as C++ text; forge.codegen's own part, not its face.
#pragma once

#include <string>
#include <vector>

#include "cppliteral/cppliteral.h"
#include "forge/spec/spec.h"

namespace gps::forge::codegen {

inline std::string quoted(const std::string& text) { return cppLiteral(text); }
const char* boolean(bool value);
std::string number(float value);
std::string caps(const Port& port);              // readCaps("...")

const char* typeOf(const Property& property);    // "int32_t"
// The property's default; a number's minimum and maximum after it.
std::vector<std::string> valuesOf(const Property& property);

}  // namespace gps::forge::codegen
