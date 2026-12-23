// literal.cc – see literal.h.
// SPDX-License-Identifier: MIT
#include "forge/codegen/literal.h"

#include <charconv>
#include <cstdint>
#include <limits>
#include <string>
#include <variant>
#include <vector>

#include "forge/spec/spec.h"

namespace gps::forge::codegen {
namespace {

// As printf's %.<digits>g, whatever the locale.
std::string General(double value, int digits) {
  char text[64];
  const auto end = std::to_chars(text, text + sizeof text, value,
                                 std::chars_format::general, digits)
                       .ptr;
  return std::string(text, end);
}

struct Literal {
  const Property& property;
  std::string type = TypeOf(property);

  std::string operator()(double value) const {
    const int digits = property.type == PropertyType::kFloat
                           ? std::numeric_limits<float>::max_digits10
                           : std::numeric_limits<double>::max_digits10;
    return "static_cast<" + type + ">(" + General(value, digits) + ")";
  }
  std::string operator()(std::uint64_t value) const {
    return type + "{" + std::to_string(value) + "ULL}";
  }
  std::string operator()(std::int64_t value) const {
    // "-9223372036854775808LL" is no literal: C++ reads the minus apart, and
    // the number alone is out of range.
    const auto least = property.type == PropertyType::kInt
                           ? std::numeric_limits<std::int32_t>::min()
                           : std::numeric_limits<std::int64_t>::min();
    if (value == least) return "std::numeric_limits<" + type + ">::min()";
    return type + "{" + std::to_string(value) + "LL}";
  }
};

}  // namespace

const char* Boolean(bool value) { return value ? "true" : "false"; }
std::string Number(float value) {
  return General(value, std::numeric_limits<float>::max_digits10);
}
std::string Caps(const Port& port) {
  return "readCaps(" + Quoted(CapsText(port)) + ")";
}

const char* TypeOf(const Property& property) {
  switch (property.type) {
    case PropertyType::kBool:
      return "bool";
    case PropertyType::kInt:
      return "int32_t";
    case PropertyType::kUInt:
      return "uint32_t";
    case PropertyType::kInt64:
      return "int64_t";
    case PropertyType::kUInt64:
      return "uint64_t";
    case PropertyType::kFloat:
      return "float";
    case PropertyType::kDouble:
      return "double";
    case PropertyType::kString:
      return "std::string";
  }
  return "";
}

std::vector<std::string> ValuesOf(const Property& property) {
  if (property.type == PropertyType::kString) {
    return {"std::string(" + Quoted(property.default_value) + ")"};
  }
  if (property.type == PropertyType::kBool) {
    return {Boolean(BoolOf(property.default_value).value_or(false))};
  }
  const auto range = RangeOf(property);
  if (!range) return {"{}"};  // a definition that forge.spec refuses
  const Literal literal{property};
  return {std::visit(literal, range->value), std::visit(literal, range->min),
          std::visit(literal, range->max)};
}

}  // namespace gps::forge::codegen
