// json_test.cpp – JSON text: nesting, escaping, numbers.
#include "json/json.h"
#include "testing/check.h"

int main() {
    gps::json::Writer w;
    w.beginObject().key("a").string("x\"y\n").key("n").number(1.5).key("i").integer(-3).key("list").beginArray();
    w.boolean(true).null().number(1.0 / 0.0).end().end();
    CHECK_EQ(w.str(), std::string("{\"a\":\"x\\\"y\\n\",\"n\":1.5,\"i\":-3,\"list\":[true,null,null]}"));
    CHECK_EQ(gps::json::escape(std::string("\x01") + "ç\xff"), std::string("\\u0001ç\xEF\xBF\xBD"));
    return gps::testing::finish("json_test");
}
