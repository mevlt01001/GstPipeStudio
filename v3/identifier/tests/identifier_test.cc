// identifier_test.cc – what people type, and the name it becomes.
// SPDX-License-Identifier: MIT
#include "identifier/identifier.h"

#include <string>

#include "testing/check.h"

int main() {
  using gps::Identifier;
  GPS_CHECK_EQ(Identifier("mirror", "my_"), std::string("mirror"));
  GPS_CHECK_EQ(Identifier("Mirror", "my_"), std::string("mirror"));
  GPS_CHECK_EQ(Identifier("  My Red--Effect! ", "my_"),
               std::string("my_red_effect"));
  GPS_CHECK_EQ(Identifier("Kırmızı ÇİZGİ", "my_"),
               std::string("kirmizi_cizgi"));
  GPS_CHECK_EQ(Identifier("3d", "my_"), std::string("my_3d"));
  GPS_CHECK_EQ(Identifier("_a_", "my_"), std::string("a"));
  GPS_CHECK_EQ(Identifier("漢字 x", "my_"), std::string("x"));
  GPS_CHECK_EQ(Identifier("", "my_"), std::string());
  GPS_CHECK_EQ(Identifier("?!", "my_"), std::string());
  return gps::testing::Finish("identifier_test");
}
