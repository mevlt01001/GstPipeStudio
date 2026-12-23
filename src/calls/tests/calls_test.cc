// calls_test.cc – calls: which values each kind of argument takes, what a call
// that is not right is told, and reading arguments.
// SPDX-License-Identifier: MIT
#include "calls/calls.h"

#include <cstdio>
#include <string>
#include <vector>

#include "json/json.h"
#include "testing/check.h"

int main() {
  using gps::calls::Argument;
  using Type = Argument::Type;
  const std::vector<Argument> takes{
      {"name", Type::kText, "a name", true},
      {"size", Type::kNumber, "how big"},
      {"on", Type::kFlag, "whether"},
      {"props", Type::kObject, "texts by name", false, true},
      {"kind", Type::kText, "which", false, false, {"a", "b"}},
      {"items", Type::kList, "objects"},
      {"old", Type::kText}};  // no help: taken, nobody is told
  auto problem = [&](const std::string& text) {
    const auto why = gps::calls::Problem(takes, *gps::json::Parse(text));
    return why ? *why : std::string();
  };

  std::puts("-- right: a text may be a number or a flag; null is not given");
  GPS_CHECK_EQ(problem(R"({"name":1,"size":2,"on":true,"kind":"a",
                            "props":{"x":1,"y":null},"items":[],"old":"x"})"),
               std::string());
  GPS_CHECK_EQ(problem(R"({"name":"n","size":null})"), std::string());

  std::puts("-- not right: what it is told");
  GPS_CHECK_EQ(problem("{}"), std::string("name is missing"));
  GPS_CHECK_EQ(problem(R"({"name":"n","colour":1})"),
               std::string("unknown field \"colour\"; it takes name, size, "
                           "on, props, kind, items"));
  GPS_CHECK_EQ(problem(R"({"name":"n","size":"big"})"),
               std::string("size must be a number"));
  GPS_CHECK_EQ(problem(R"({"name":"n","kind":"c"})"),
               std::string("kind must be one of a, b"));
  GPS_CHECK_EQ(problem(R"({"name":"n","items":{}})"),
               std::string("items must be a list of objects"));

  std::puts("-- read");
  const auto v = *gps::json::Parse(R"({"t":true,"n":3,"s":"x","z":null})");
  GPS_CHECK(gps::calls::Text(v, "t") == "true" &&
            gps::calls::Text(v, "s") == "x" &&
            gps::calls::Text(v, "z").empty());
  GPS_CHECK(gps::calls::Number(v, "n", 0) == 3 &&
            gps::calls::Number(v, "q", 7) == 7);
  GPS_CHECK(gps::calls::Flag(v, "t", false) && !gps::calls::Given(v, "z"));
  return gps::testing::Finish("calls_test");
}
