// utf8_test.cc – letters of one to four bytes, and bytes that are none.
// SPDX-License-Identifier: MIT
#include "utf8/utf8.h"

#include <cstdio>
#include <string>

#include "testing/check.h"

namespace {

// "size:code" of the letter the text begins with.
std::string First(const std::string& text) {
  const gps::utf8::Letter letter = gps::utf8::LetterAt(text, 0);
  char out[32];
  std::snprintf(out, sizeof out, "%zu:%X", letter.size,
                static_cast<unsigned>(letter.code));
  return out;
}

}  // namespace

int main() {
  std::puts("-- letters");
  GPS_CHECK_EQ(First("a"), "1:61");
  GPS_CHECK_EQ(First(std::string(1, '\0')), "1:0");
  GPS_CHECK_EQ(First("ç"), "2:E7");
  GPS_CHECK_EQ(First("→"), "3:2192");
  GPS_CHECK_EQ(First("😀"), "4:1F600");
  GPS_CHECK_EQ(First("\xF4\x8F\xBF\xBF"), "4:10FFFF");
  GPS_CHECK_EQ(gps::utf8::LetterAt("aç", 1).size, 2U);

  std::puts("-- no letters");
  for (const char* broken : {
           "\x80",              // the inside of one
           "\xC3",              // cut
           "\xC3(",             // the second byte is another letter
           "\xC0\xAF",          // '/' in two bytes
           "\xE0\x80\xAF",      // and in three
           "\xF0\x80\x80\xAF",  // and in four
           "\xED\xA0\x80",      // half of a UTF-16 pair
           "\xF4\x90\x80\x80",  // above the last one
           "\xFF",
       }) {
    GPS_CHECK_EQ(First(broken), "0:0");
  }
  return gps::testing::Finish("utf8_test");
}
