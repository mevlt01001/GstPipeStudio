// json_test.cc – JSON text: nesting, escaping, numbers; reading back.
// SPDX-License-Identifier: MIT
#include "json/json.h"

#include "testing/check.h"

int main() {
  gps::json::Writer w;
  w.BeginObject()
      .Key("a")
      .String("x\"y\n")
      .Key("n")
      .Number(1.5)
      .Key("i")
      .Integer(-3)
      .Key("list")
      .BeginArray();
  w.Boolean(true).Null().Number(1.0 / 0.0).End().End();
  GPS_CHECK_EQ(w.str(), std::string("{\"a\":\"x\\\"y\\n\",\"n\":1.5,\"i\":-3,"
                                    "\"list\":[true,null,null]}"));
  GPS_CHECK_EQ(gps::json::Escape(std::string("\x01") + "ç\xff"),
               std::string("\\u0001ç\xEF\xBF\xBD"));
  auto v = gps::json::Parse(w.str());
  GPS_CHECK(v && v->type == gps::json::Value::Type::kObject &&
            v->Find("a")->text == "x\"y\n" && v->Find("i")->number == -3);
  GPS_CHECK(v && v->Find("list")->items.size() == 3 &&
            v->Find("list")->items[1].type == gps::json::Value::Type::kNull);
  GPS_CHECK(!v->Find("missing"));
  auto u = gps::json::Parse("\"\\u00e7\\ud83d\\ude00\"");
  GPS_CHECK(u && u->text == "ç\xF0\x9F\x98\x80");
  GPS_CHECK(!gps::json::Parse("{\"a\":1,}") && !gps::json::Parse("[1] 2") &&
            !gps::json::Parse(""));
  GPS_CHECK(!gps::json::Parse(std::string(100, '[') + std::string(100, ']')));
  const std::string compact =
      "{\"a\":\"x:{,\\\"}\",\"b\":[1,{\"c\":[]}],\"d\":{}}";
  const std::string shown = gps::json::Indented(compact);
  GPS_CHECK_EQ(
      shown,
      std::string(
          "{\n    \"a\": \"x:{,\\\"}\",\n    \"b\": [\n        1,\n        {\n "
          "           \"c\": []\n        }\n    ],\n    \"d\": {}\n}\n"));
  GPS_CHECK(gps::json::Parse(shown));
  const std::string written =
      "{\"z\":[1.50,12345678901234567890,-1e3],\"a\":{\"t\":\"x\\n\",\"n\":"
      "null,\"b\":[true,{},[]]}}";
  GPS_CHECK_EQ(
      std::string(gps::json::Writer().value(*gps::json::Parse(written)).str()),
      written);
  GPS_CHECK_EQ(std::string(gps::json::Writer()
                               .BeginArray()
                               .Raw("{\"a\":1}")
                               .Raw("2")
                               .End()
                               .str()),
               std::string("[{\"a\":1},2]"));
  {
    const auto all = gps::json::Parse(R"({"a":[1,{"b":"c"}]})");
    GPS_CHECK(gps::json::At(*all, "") == &*all);
    GPS_CHECK_EQ(gps::json::At(*all, "/a/1/b")->text, std::string("c"));
    for (const char* none : {"/a/2", "/a/x", "/a/", "/b", "a", "/a/0/b"}) {
      GPS_CHECK(gps::json::At(*all, none) == nullptr);
    }
  }
  return gps::testing::Finish("json_test");
}
