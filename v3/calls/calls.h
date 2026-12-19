// calls.h – the arguments a JSON call takes: what each is, the check of a
// call, and reading them.
// Secret: the kinds of argument and which JSON values each takes (a text is
// also a number, true or false), what a call that is not right is told, and
// that null is as if the argument were not given unless it says something.
// The MCP's tools, the document's edit operations and the programs that take
// them read their calls through this.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_CALLS_CALLS_H_
#define GPS_V3_CALLS_CALLS_H_

#include <optional>
#include <string>
#include <vector>

#include "json/json.h"

namespace gps::calls {

struct Argument {
  enum class Type {
    kText,
    kNumber,
    kFlag,
    kObject,
    kJson,
    kList
  };  // Text: a number, true and false are taken too; Object: texts by
      // name; Json: any object, also as a text; List: of objects
  std::string name;
  Type type = Type::kText;
  std::string help = {};  // "": taken and ignored, or another name of one;
                          // nobody is told about it
  bool required = false;
  bool nullable = false;  // null says something; otherwise it is as if the
                          // argument were not given
  std::vector<std::string> one_of = {};
};

// Why it cannot be one, or nullopt: an argument nobody knows, a missing one, a
// wrong type.
std::optional<std::string> Problem(const std::vector<Argument>& takes,
                                   const json::Value& given);

const json::Value* Given(const json::Value& arguments,
                         const char* name);  // nullptr: not there, or null
std::string Text(const json::Value& arguments,
                 const char* name);  // "" when it is not given
std::string TextOf(const json::Value& value);
double Number(const json::Value& arguments, const char* name, double otherwise);
bool Flag(const json::Value& arguments, const char* name, bool otherwise);

}  // namespace gps::calls

#endif  // GPS_V3_CALLS_CALLS_H_
