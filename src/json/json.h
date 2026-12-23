// json.h – writes and reads JSON text; no dependency, the output is always
// valid UTF-8. Secret (C43): JSON syntax and escaping. Which keys a message has
// is wire's. The reader joined in step 2d (the engine worker's protocol);
// carried over from v2 pipeline/wire/json.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_JSON_JSON_H_
#define GPS_V3_JSON_JSON_H_

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace gps::json {

struct Value;

class Writer {
 public:
  Writer& BeginObject();
  Writer& BeginArray();
  Writer& End();  // closes the innermost object or array
  Writer& Key(
      const std::string& name);  // inside an object, followed by one value
  Writer& String(const std::string& value);
  Writer& Number(double value);  // NaN and infinity become null
  Writer& Integer(std::int64_t value);
  Writer& Boolean(bool value);
  Writer& Null();
  Writer& value(const Value& value);     // as it was read: a number as written,
                                         // members in their order
  Writer& Raw(const std::string& json);  // JSON text written elsewhere
  const std::string& str() const { return out_; }

 private:
  void BeforeValue();
  std::string out_;
  std::vector<bool>
      first_;  // one per open object or array: nothing written inside yet
  std::vector<char> kind_;  // '{' or '['
  bool afterKey_ = false;
};

// The text as the inside of a JSON string literal; invalid UTF-8 becomes
// U+FFFD.
std::string Escape(const std::string& text);
// The same JSON for people to read and edit: a member or an item per line, four
// spaces deeper each level.
std::string Indented(const std::string& json);

// One parsed JSON value. A number keeps its text as written as well.
struct Value {
  enum class Type { kNull, kBool, kNumber, kString, kArray, kObject };
  Type type = Type::kNull;
  bool boolean = false;
  double number = 0;
  std::string text;          // String; a Number as written
  std::vector<Value> items;  // Array
  std::vector<std::pair<std::string, Value>>
      members;  // Object, in the order written

  const Value* Find(const std::string& key)
      const;  // nullptr when the object has no such member
};

// nullopt when the text is not exactly one JSON value (at most 64 levels deep).
std::optional<Value> Parse(const std::string& text);
// The value a JSON pointer ("/hooks/0/body", from all) names; nullptr when
// there is none. Keys with "~" or "/" in them are not looked for.
const Value* At(const Value& all, const std::string& pointer);
// A JSON number read the same way whatever the process locale is; 0 when the
// text is no number.
double Number(const std::string& text);

}  // namespace gps::json

#endif  // GPS_V3_JSON_JSON_H_
