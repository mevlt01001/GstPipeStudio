// wire_test.cpp – v2's JSON shape of RunResult and ErrorReply.
#include "testing/check.h"
#include "wire/wire.h"

using End = gps::engine::RunResult::End;

int main() {
    CHECK_EQ(gps::wire::toJson(gps::engine::RunResult{End::Eos, "", "", 12.5}), std::string("{\"status\":\"eos\",\"message\":\"\",\"ms\":12.5}"));
    CHECK_EQ(gps::wire::toJson(gps::engine::RunResult{End::Refused, "a \"b\"", "a", 1}),
             std::string("{\"status\":\"refused\",\"message\":\"a \\\"b\\\"\",\"ms\":1}"));
    CHECK_EQ(gps::wire::toJson(gps::wire::ErrorReply{"bad"}), std::string("{\"error\":\"bad\"}"));
    return gps::testing::finish("wire_test");
}
