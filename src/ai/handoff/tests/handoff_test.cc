// handoff_test.cc – the question an AI app is opened with, and its address.
// SPDX-License-Identifier: MIT
#include "ai/handoff/handoff.h"

#include <cstdio>
#include <string>
#include <vector>

#include "testing/check.h"

namespace ai = gps::ai;
using gps::testing::Contains;

int main() {
  std::puts("-- what the studio found is in it, and what to do");
  std::string q =
      ai::QuestionOf({{"dec", "let nothing out."}, {"", "Stuck."}}, "Turkish");
  GPS_CHECK(Contains(q, "\n- dec: let nothing out.\n- Stuck.\n"));
  GPS_CHECK(Contains(q, "check it again") && q.ends_with("Answer in Turkish."));
  GPS_CHECK(!Contains(ai::QuestionOf({}, ""), "does not work") &&
            !Contains(ai::QuestionOf({}, ""), "Answer in"));

  std::puts(
      "-- not without end, and a file's words make no lines of their own");
  q = ai::QuestionOf(
      std::vector<ai::Trouble>(9, {"a\nb", std::string(299, 'x') + "ğğğğğ"}),
      "");
  GPS_CHECK(q.size() < 2200 && Contains(q, "- a b: xxx") &&
            Contains(q, "x…\n"));

  std::puts("-- the address: every letter arrives");
  GPS_CHECK_EQ(ai::AppAddress("a b&c=ğ\n%"),
               "claude://code/new?q=a%20b%26c%3D%C4%9F%0A%25");
  return gps::testing::Finish("handoff_test");
}
