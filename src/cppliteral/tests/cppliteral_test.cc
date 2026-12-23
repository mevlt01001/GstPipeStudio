// cppliteral_test.cc – what is written; that a compiler reads it back is tested
// on the packages gps-ship makes.
// SPDX-License-Identifier: MIT
#include "cppliteral/cppliteral.h"

#include "testing/check.h"

int main() {
  GPS_CHECK_EQ(gps::CppLiteral(""), std::string(R"("")"));
  GPS_CHECK_EQ(gps::CppLiteral(R"(a "b" \c ??/)"),
               std::string(R"("a \"b\" \\c ??/")"));
  GPS_CHECK_EQ(gps::CppLiteral("x\n1\t\x7f"),
               std::string(R"("x\0121\011\177")"));
  GPS_CHECK_EQ(gps::CppLiteral("\xc3\xbc"), std::string(R"("\303\274")"));
  return gps::testing::Finish("cppliteral_test");
}
