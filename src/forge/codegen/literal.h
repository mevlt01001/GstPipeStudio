// literal.h – values as C++ text; forge.codegen's own part, not its face.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_FORGE_CODEGEN_LITERAL_H_
#define GPS_V3_FORGE_CODEGEN_LITERAL_H_

#include <string>
#include <vector>

#include "cppliteral/cppliteral.h"
#include "forge/spec/spec.h"

namespace gps::forge::codegen {

inline std::string Quoted(const std::string& text) { return CppLiteral(text); }
const char* Boolean(bool value);
std::string Number(float value);
std::string Caps(const Port& port);  // readCaps("...")

const char* TypeOf(const Property& property);  // "int32_t"
// The property's default; a number's minimum and maximum after it.
std::vector<std::string> ValuesOf(const Property& property);

}  // namespace gps::forge::codegen

#endif  // GPS_V3_FORGE_CODEGEN_LITERAL_H_
