// calls.cc – see calls.h.
// SPDX-License-Identifier: MIT
#include "calls/calls.h"

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

#include "json/json.h"

namespace gps::calls {
namespace {

using Type = Argument::Type;
using Is = json::Value::Type;

bool IsText(const json::Value& v, bool or_null) {
  return v.type == Is::kString || v.type == Is::kNumber ||
         v.type == Is::kBool || (or_null && v.type == Is::kNull);
}

// What the argument must be, when this is not it.
std::optional<std::string> Wrong(const Argument& a, const json::Value& v) {
  switch (a.type) {
    case Type::kText:
      if (!IsText(v, a.nullable)) return "text";
      if (!a.one_of.empty() && std::find(a.one_of.begin(), a.one_of.end(),
                                         TextOf(v)) == a.one_of.end()) {
        std::string all;
        for (const std::string& o : a.one_of) {
          all += (all.empty() ? "one of " : ", ") + o;
        }
        return all;
      }
      return std::nullopt;
    case Type::kNumber:
      return v.type == Is::kNumber ? std::nullopt
                                   : std::optional<std::string>("a number");
    case Type::kFlag:
      return v.type == Is::kBool ? std::nullopt
                                 : std::optional<std::string>("true or false");
    case Type::kObject: {
      bool good = v.type == Is::kObject;
      for (const auto& member : v.members) {
        good = good && IsText(member.second, a.nullable);
      }
      return good ? std::nullopt
                  : std::optional<std::string>(
                        "an object with a text, a number, true or false for "
                        "each name");
    }
    case Type::kJson:
      return v.type == Is::kObject || v.type == Is::kString
                 ? std::nullopt
                 : std::optional<std::string>("an object");
    case Type::kList:
      return v.type == Is::kArray
                 ? std::nullopt
                 : std::optional<std::string>("a list of objects");
  }
  return std::nullopt;
}

}  // namespace

std::optional<std::string> Problem(const std::vector<Argument>& takes,
                                   const json::Value& given) {
  for (const auto& [name, value] : given.members) {
    const auto a =
        std::find_if(takes.begin(), takes.end(),
                     [&, n = name](const Argument& x) { return x.name == n; });
    if (a == takes.end()) {
      std::string all;
      for (const Argument& x : takes) {
        if (!x.help.empty()) all += (all.empty() ? "" : ", ") + x.name;
      }
      return "unknown field \"" + name + "\"; it takes " +
             (all.empty() ? "none" : all);
    }
    if (value.type == Is::kNull && !a->nullable) continue;
    if (auto must = Wrong(*a, value)) return name + " must be " + *must;
  }
  for (const Argument& a : takes) {
    if (a.required && !Given(given, a.name.c_str())) {
      return a.name + " is missing";
    }
  }
  return std::nullopt;
}

const json::Value* Given(const json::Value& arguments, const char* name) {
  const json::Value* v = arguments.Find(name);
  return v && v->type != Is::kNull ? v : nullptr;
}

std::string TextOf(const json::Value& value) {
  if (value.type == Is::kBool) return value.boolean ? "true" : "false";
  return value.text;
}

std::string Text(const json::Value& arguments, const char* name) {
  const json::Value* v = Given(arguments, name);
  return v ? TextOf(*v) : "";
}

double Number(const json::Value& arguments, const char* name,
              double otherwise) {
  const json::Value* v = Given(arguments, name);
  return v ? v->number : otherwise;
}

bool Flag(const json::Value& arguments, const char* name, bool otherwise) {
  const json::Value* v = Given(arguments, name);
  return v ? v->boolean : otherwise;
}

}  // namespace gps::calls
