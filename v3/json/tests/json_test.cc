// json_test.cc – JSON text: nesting, escaping, numbers; reading back.
// SPDX-License-Identifier: MIT
#include "json/json.h"

#include "testing/check.h"

int main() {
  gps::json::Writer w;
  w.BeginObject()
      .key("a")
      .string("x\"y\n")
      .key("n")
      .number(1.5)
      .key("i")
      .integer(-3)
      .key("list")
      .BeginArray();
  w.boolean(true).null().number(1.0 / 0.0).end().end();
  GPS_CHECK_EQ(w.str(), std::string("{\"a\":\"x\\\"y\\n\",\"n\":1.5,\"i\":-3,"
                                    "\"list\":[true,null,null]}"));
  GPS_CHECK_EQ(gps::json::escape(std::string("\x01") + "ç\xff"),
               std::string("\\u0001ç\xEF\xBF\xBD"));
  auto v = gps::json::parse(w.str());
  GPS_CHECK(v && v->type == gps::json::Value::Type::kObject &&
            v->find("a")->text == "x\"y\n" && v->find("i")->number == -3);
  GPS_CHECK(v && v->find("list")->items.size() == 3 &&
            v->find("list")->items[1].type == gps::json::Value::Type::kNull);
  GPS_CHECK(!v->find("missing"));
  auto u = gps::json::parse("\"\\u00e7\\ud83d\\ude00\"");
  GPS_CHECK(u && u->text == "ç\xF0\x9F\x98\x80");
  GPS_CHECK(!gps::json::parse("{\"a\":1,}") && !gps::json::parse("[1] 2") &&
            !gps::json::parse(""));
  GPS_CHECK(!gps::json::parse(std::string(100, '[') + std::string(100, ']')));
  const std::string compact =
      "{\"a\":\"x:{,\\\"}\",\"b\":[1,{\"c\":[]}],\"d\":{}}";
  const std::string shown = gps::json::indented(compact);
  GPS_CHECK_EQ(
      shown,
      std::string(
          "{\n    \"a\": \"x:{,\\\"}\",\n    \"b\": [\n        1,\n        {\n "
          "           \"c\": []\n        }\n    ],\n    \"d\": {}\n}\n"));
  GPS_CHECK(gps::json::parse(shown));
  const std::string written =
      "{\"z\":[1.50,12345678901234567890,-1e3],\"a\":{\"t\":\"x\\n\",\"n\":"
      "null,\"b\":[true,{},[]]}}";
  GPS_CHECK_EQ(
      std::string(gps::json::Writer().value(*gps::json::parse(written)).str()),
      written);
  GPS_CHECK_EQ(std::string(gps::json::Writer()
                               .BeginArray()
                               .raw("{\"a\":1}")
                               .raw("2")
                               .end()
                               .str()),
               std::string("[{\"a\":1},2]"));
  return gps::testing::finish("json_test");
}
