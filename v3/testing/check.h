// check.h – the smallest test helper: CHECK and CHECK_EQ count failures, finish() turns them into the exit code.
#pragma once

#include <cstdio>
#include <sstream>
#include <string>

namespace gps::testing {

inline int& failures() {
    static int count = 0;
    return count;
}

template <class T>
std::string shown(const T& value) {
    std::ostringstream out;
    out << value;
    return out.str();
}

inline int finish(const char* name) {
    std::printf("%s: %s\n", name, failures() ? "FAILED" : "ok");
    return failures() ? 1 : 0;
}

inline bool contains(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

}  // namespace gps::testing

#define CHECK(cond)                                                                  \
    do {                                                                             \
        if (!(cond)) {                                                               \
            ++gps::testing::failures();                                              \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);              \
        }                                                                            \
    } while (0)

#define CHECK_EQ(actual, expected)                                                   \
    do {                                                                             \
        const auto& a_ = (actual);                                                   \
        const auto& e_ = (expected);                                                 \
        if (!(a_ == e_)) {                                                           \
            ++gps::testing::failures();                                              \
            std::printf("FAIL %s:%d: %s\n   got:  %s\n   want: %s\n", __FILE__, __LINE__, #actual, \
                        gps::testing::shown(a_).c_str(), gps::testing::shown(e_).c_str()); \
        }                                                                            \
    } while (0)
