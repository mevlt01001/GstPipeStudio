// json.h – writes JSON text; no dependency, the output is always valid UTF-8.
// Secret (C43): JSON syntax and escaping. Which keys a message has is wire's.
// Step 1 writes only; the reader arrives when a step needs one.
#pragma once

#include <string>
#include <vector>

namespace gps::json {

class Writer {
public:
    Writer& beginObject();
    Writer& beginArray();
    Writer& end();                          // closes the innermost object or array
    Writer& key(const std::string& name);   // inside an object, followed by one value
    Writer& string(const std::string& value);
    Writer& number(double value);           // NaN and infinity become null
    Writer& integer(long long value);
    Writer& boolean(bool value);
    Writer& null();
    const std::string& str() const { return out_; }

private:
    void beforeValue();
    std::string out_;
    std::vector<bool> first_;  // one per open object or array: nothing written inside yet
    std::vector<char> kind_;   // '{' or '['
    bool afterKey_ = false;
};

// The text as the inside of a JSON string literal; invalid UTF-8 becomes U+FFFD.
std::string escape(const std::string& text);

}  // namespace gps::json
