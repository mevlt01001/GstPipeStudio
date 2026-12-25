// colors_test.cc – every role has a colour in both schemes, and what is written
// can be read on what it stands on.
// SPDX-License-Identifier: MIT
#include "colors/colors.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "testing/check.h"

namespace {

using Scheme = gps::colors::Roles<const char*>;

// WCAG 2's contrast of two colours: 1 (the same) to 21 (black on white).
double Contrast(const std::string& a, const std::string& b) {
  const auto light = [](const std::string& color) {
    double sum = 0;
    constexpr double kWeight[] = {0.2126, 0.7152, 0.0722};
    for (int i = 0; i < 3; ++i) {
      const double part =
          std::strtol(color.substr(1 + (2 * i), 2).c_str(), nullptr, 16) /
          255.0;
      sum += kWeight[i] * (part <= 0.04045
                               ? part / 12.92
                               : std::pow((part + 0.055) / 1.055, 2.4));
    }
    return sum;
  };
  const auto [low, high] = std::minmax({light(a), light(b)});
  return (high + 0.05) / (low + 0.05);
}

void Check(const char* name, const Scheme& scheme) {
  std::printf("-- %s: every role is \"#rrggbb\"\n", name);
  int roles = 0;
  (void)scheme.As([&roles](const char* color) {
    const std::string text = color ? color : "";
    GPS_CHECK(text.size() == 7 && text[0] == '#' &&
              text.find_first_not_of("0123456789abcdef", 1) ==
                  std::string::npos);
    return ++roles;
  });
  GPS_CHECK_EQ(roles, 34);

  std::puts("-- text can be read where it stands");
  for (const char* paper : {scheme.background, scheme.panel, scheme.raised,
                            scheme.element_header, scheme.template_header}) {
    GPS_CHECK(Contrast(scheme.text, paper) >= 7);
    GPS_CHECK(Contrast(scheme.muted, paper) >= 4.5);
  }
  GPS_CHECK(Contrast(scheme.on_accent, scheme.accent) >= 4.5);
  GPS_CHECK(Contrast(scheme.on_run, scheme.run) >= 4.5);
  GPS_CHECK(Contrast(scheme.note_ink, scheme.note) >= 4.5);
  GPS_CHECK(Contrast(scheme.link, scheme.background) >= 3);
}

}  // namespace

int main() {
  Check("dark", gps::colors::Dark());
  Check("light", gps::colors::Light());
  return gps::testing::Finish("colors_test");
}
