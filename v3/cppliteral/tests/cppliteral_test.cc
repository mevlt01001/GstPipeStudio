// cppliteral_test.cc – what is written; that a compiler reads it back is tested
// on the packages gps-ship makes.
// SPDX-License-Identifier: MIT
#include "cppliteral/cppliteral.h"

#include "testing/check.h"

int main() {
  CHECK_EQ(gps::cppLiteral(""), std::string(R"("")"));
  CHECK_EQ(gps::cppLiteral(R"(a "b" \c ??/)"),
           std::string(R"("a \"b\" \\c ??/")"));
  CHECK_EQ(gps::cppLiteral("x\n1\t\x7f"), std::string(R"("x\0121\011\177")"));
  CHECK_EQ(gps::cppLiteral("\xc3\xbc"), std::string(R"("\303\274")"));
  return gps::testing::finish("cppliteral_test");
}
