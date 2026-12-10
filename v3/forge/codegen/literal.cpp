// literal.cpp – see literal.h.
#include "forge/codegen/literal.h"

#include <charconv>
#include <limits>

namespace gps::forge::codegen {
namespace {

// As printf's %.<digits>g, whatever the locale.
std::string general(double value, int digits) {
    char text[64];
    const auto end = std::to_chars(text, text + sizeof text, value, std::chars_format::general, digits).ptr;
    return std::string(text, end);
}

struct Literal {
    const Property& property;
    std::string type = typeOf(property);

    std::string operator()(double value) const {
        const int digits = property.type == PropertyType::Float ? std::numeric_limits<float>::max_digits10 : std::numeric_limits<double>::max_digits10;
        return "static_cast<" + type + ">(" + general(value, digits) + ")";
    }
    std::string operator()(std::uint64_t value) const { return type + "{" + std::to_string(value) + "ULL}"; }
    std::string operator()(std::int64_t value) const {
        // "-9223372036854775808LL" is no literal: C++ reads the minus apart, and the number alone is out of range.
        const auto least = property.type == PropertyType::Int ? std::numeric_limits<std::int32_t>::min() : std::numeric_limits<std::int64_t>::min();
        if (value == least) return "std::numeric_limits<" + type + ">::min()";
        return type + "{" + std::to_string(value) + "LL}";
    }
};

}  // namespace

std::string quoted(const std::string& text) {
    std::string out = "\"";
    for (const char c : text) {
        const auto byte = static_cast<unsigned char>(c);
        if (byte < 32 || byte > 126) {  // three octal digits: the next character cannot join the escape
            for (const int shift : {6, 3, 0}) out += (shift == 6 ? "\\" : "") + std::string(1, static_cast<char>('0' + (byte >> shift & 7)));
            continue;
        }
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out + '"';
}

const char* boolean(bool value) { return value ? "true" : "false"; }
std::string number(float value) { return general(value, std::numeric_limits<float>::max_digits10); }
std::string caps(const Port& port) { return "readCaps(" + quoted(capsText(port)) + ")"; }

const char* typeOf(const Property& property) {
    switch (property.type) {
        case PropertyType::Bool: return "bool";
        case PropertyType::Int: return "int32_t";
        case PropertyType::UInt: return "uint32_t";
        case PropertyType::Int64: return "int64_t";
        case PropertyType::UInt64: return "uint64_t";
        case PropertyType::Float: return "float";
        case PropertyType::Double: return "double";
        case PropertyType::String: return "std::string";
    }
    return "";
}

std::vector<std::string> valuesOf(const Property& property) {
    if (property.type == PropertyType::String) return {"std::string(" + quoted(property.defaultValue) + ")"};
    if (property.type == PropertyType::Bool) return {boolean(boolOf(property.defaultValue).value_or(false))};
    const auto range = rangeOf(property);
    if (!range) return {"{}"};  // a definition that forge.spec refuses
    const Literal literal{property};
    return {std::visit(literal, range->value), std::visit(literal, range->min), std::visit(literal, range->max)};
}

}  // namespace gps::forge::codegen
