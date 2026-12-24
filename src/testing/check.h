// check.h – the smallest test helper: CHECK and CHECK_EQ count failures,
// Finish() turns them into the exit code.
// SPDX-License-Identifier: MIT
#ifndef GPS_TESTING_CHECK_H_
#define GPS_TESTING_CHECK_H_

#include <cstdio>
#include <sstream>
#include <string>

namespace gps::testing {

// A test that hangs is killed: what it said until then has to be out already.
inline const bool kSaysAtOnce =
    std::setvbuf(stdout, nullptr, _IOLBF, BUFSIZ) == 0;

inline int& failures() {
  static int count = 0;
  return count;
}

template <class T>
std::string Shown(const T& value) {
  std::ostringstream out;
  out << value;
  return out.str();
}

inline int Finish(const char* name) {
  std::printf("%s: %s\n", name, failures() ? "FAILED" : "ok");
  return failures() ? 1 : 0;
}

inline bool Contains(const std::string& text, const std::string& part) {
  return text.find(part) != std::string::npos;
}

}  // namespace gps::testing

#define GPS_CHECK(cond)                                           \
  do {                                                            \
    if (!(cond)) {                                                \
      ++gps::testing::failures();                                 \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    }                                                             \
  } while (0)

#define GPS_CHECK_EQ(actual, expected)                                    \
  do {                                                                    \
    const auto a_ = (actual);                                             \
    const auto& e_ = (expected);                                          \
    if (!(a_ == e_)) {                                                    \
      ++gps::testing::failures();                                         \
      std::printf("FAIL %s:%d: %s\n   got:  %s\n   want: %s\n", __FILE__, \
                  __LINE__, #actual, gps::testing::Shown(a_).c_str(),     \
                  gps::testing::Shown(e_).c_str());                       \
    }                                                                     \
  } while (0)

#endif  // GPS_TESTING_CHECK_H_
