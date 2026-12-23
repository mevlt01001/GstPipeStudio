// altered.h – a good script with a word or a line of it changed at random, as
// a hand slips: whatever is typed is answered, never a crash.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_FORGE_SCRIPT_TESTS_ALTERED_H_
#define GPS_V3_FORGE_SCRIPT_TESTS_ALTERED_H_

#include <cctype>
#include <cstddef>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace gps::forge {

inline const char* const kGoodScript =
    "count = 0\n"
    "seen = []\n"
    "names = [\"a\"]\n"
    "\n"
    "def dim(p, k):\n"
    "    p.r = p.r / k\n"
    "    if p.x > 3:\n"
    "        return\n"
    "    p.g += 1\n"
    "\n"
    "def half(x):\n"
    "    return x / 2\n"
    "\n"
    "on frame(f):\n"
    "    count += 1\n"
    "    seen.append(count)\n"
    "    while len(seen) > 5:\n"
    "        seen.pop(0)\n"
    "    for o in f.objects():\n"
    "        if o.label not in names and o.confidence > 0.5:\n"
    "            names.append(o.label)\n"
    "        for p in o.pixels():\n"
    "            dim(p, 2)\n"
    "    for p in f.pixels():\n"
    "        p.b = f.original(p.x + 1, p.y).b\n"
    "        if p.r < 9 or not p.g > 4:\n"
    "            continue\n"
    "        dim(p, half(4))\n"
    "    n = 0\n"
    "    for i in range(3, f.width, 2):\n"
    "        n += i // 2 % 5\n"
    "    f.pixel(n, seen[0]).r = max(seen) - min(1, 2.5)\n"
    "    print(\"n\", n, seen, names[-1], sum(seen), half(n))\n";

// The same `seed`, the same script.
inline std::string Altered(unsigned seed) {
  static const std::vector<std::string> kWords{
      "0",         "2.5",     "\"a\"", "True", "count",   "seen",   "f",
      "p",         "o",       "p.r",   "o.x",  "seen[0]", "[]",     "[1, 2]",
      "half(2)",   "f.found", "-",     "/",    "in",      "not",    "=",
      "+=",        "(",       ")",     ":",    "f.pixel", "return", "def",
      "on",        "for",     "",      "    ", "#",       "cpp:",   ".",
      "sum(seen)", "else",    "pass"};
  std::vector<std::string> lines{""};
  for (const char c : std::string(kGoodScript)) {
    if (c == '\n') {
      lines.emplace_back();
    } else {
      lines.back() += c;
    }
  }
  std::mt19937 random(seed);
  const auto below = [&random](size_t n) { return random() % n; };
  for (size_t changes = 1 + below(3); changes > 0; --changes) {
    std::string& line = lines[below(lines.size())];
    const size_t what = below(10);
    if (what == 0) {
      const std::string again = line;
      lines.insert(
          lines.begin() + static_cast<std::ptrdiff_t>(below(lines.size())),
          again);
    } else if (what == 1) {
      std::swap(line, lines[below(lines.size())]);
    } else if (!line.empty()) {
      const auto part = [](char c) {
        return std::isalnum(static_cast<unsigned char>(c)) != 0;
      };
      const size_t at = below(line.size());
      size_t first = at;
      size_t last = at + 1;
      while (part(line[at]) && first > 0 && part(line[first - 1])) --first;
      while (part(line[at]) && last < line.size() && part(line[last])) ++last;
      line.replace(first, last - first, kWords[below(kWords.size())]);
    }
  }
  std::string out;
  for (const std::string& l : lines) out += l + "\n";
  return out;
}

}  // namespace gps::forge

#endif  // GPS_V3_FORGE_SCRIPT_TESTS_ALTERED_H_
