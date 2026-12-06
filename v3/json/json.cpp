// json.cpp – see json.h. Carried over from v2 pipeline/wire/json.
#include "json/json.h"

#include <cmath>
#include <cstdio>
#include <locale>
#include <sstream>

namespace gps::json {
namespace {

// Length of the valid UTF-8 sequence at text[i], or 0 when the bytes are not valid UTF-8.
size_t utf8Length(const std::string& text, size_t i) {
    const unsigned char c = static_cast<unsigned char>(text[i]);
    const size_t length = c < 0x80 ? 1 : (c >= 0xC2 && c <= 0xDF) ? 2 : (c >= 0xE0 && c <= 0xEF) ? 3 : (c >= 0xF0 && c <= 0xF4) ? 4 : 0;
    if (length == 0 || i + length > text.size()) return 0;
    for (size_t k = 1; k < length; ++k) {
        if ((static_cast<unsigned char>(text[i + k]) & 0xC0) != 0x80) return 0;
    }
    const unsigned char c1 = length > 1 ? static_cast<unsigned char>(text[i + 1]) : 0;
    if (c == 0xE0 && c1 < 0xA0) return 0;  // overlong
    if (c == 0xED && c1 > 0x9F) return 0;  // surrogate
    if (c == 0xF0 && c1 < 0x90) return 0;  // overlong
    if (c == 0xF4 && c1 > 0x8F) return 0;  // above U+10FFFF
    return length;
}

}  // namespace

std::string escape(const std::string& text) {
    std::string out;
    out.reserve(text.size() + 8);
    for (size_t i = 0; i < text.size();) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c == '"') out += "\\\"", ++i;
        else if (c == '\\') out += "\\\\", ++i;
        else if (c == '\n') out += "\\n", ++i;
        else if (c == '\r') out += "\\r", ++i;
        else if (c == '\t') out += "\\t", ++i;
        else if (c == '\b') out += "\\b", ++i;
        else if (c == '\f') out += "\\f", ++i;
        else if (c < 0x20 || c == 0x7F) {
            char buf[8];
            std::snprintf(buf, sizeof buf, "\\u%04x", c);
            out += buf;
            ++i;
        } else if (const size_t length = utf8Length(text, i)) {
            out.append(text, i, length);
            i += length;
        } else {
            out += "\xEF\xBF\xBD";  // U+FFFD
            ++i;
        }
    }
    return out;
}

void Writer::beforeValue() {
    if (afterKey_) {
        afterKey_ = false;
        return;
    }
    if (first_.empty()) return;
    if (!first_.back()) out_ += ',';
    first_.back() = false;
}

Writer& Writer::beginObject() {
    beforeValue();
    out_ += '{';
    first_.push_back(true);
    kind_.push_back('{');
    return *this;
}

Writer& Writer::beginArray() {
    beforeValue();
    out_ += '[';
    first_.push_back(true);
    kind_.push_back('[');
    return *this;
}

Writer& Writer::end() {
    if (kind_.empty()) return *this;
    out_ += kind_.back() == '{' ? '}' : ']';
    kind_.pop_back();
    first_.pop_back();
    return *this;
}

Writer& Writer::key(const std::string& name) {
    beforeValue();
    out_ += '"' + escape(name) + "\":";
    afterKey_ = true;
    return *this;
}

Writer& Writer::string(const std::string& value) {
    beforeValue();
    out_ += '"' + escape(value) + '"';
    return *this;
}

Writer& Writer::number(double value) {
    beforeValue();
    if (!std::isfinite(value)) {
        out_ += "null";
        return *this;
    }
    std::ostringstream text;
    text.imbue(std::locale::classic());  // "1.5" whatever the process locale is
    text.precision(15);
    text << value;
    out_ += text.str();
    return *this;
}

Writer& Writer::integer(long long value) {
    beforeValue();
    out_ += std::to_string(value);
    return *this;
}

Writer& Writer::boolean(bool value) {
    beforeValue();
    out_ += value ? "true" : "false";
    return *this;
}

Writer& Writer::null() {
    beforeValue();
    out_ += "null";
    return *this;
}

}  // namespace gps::json
