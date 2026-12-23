// identifier.cc – a letter at a time; everything else is one underscore.
// SPDX-License-Identifier: MIT
#include "identifier/identifier.h"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

namespace gps {
namespace {

// Letters that have a plain one (in UTF-8): Turkish, and its neighbours'.
constexpr std::array<std::pair<std::string_view, char>, 26> kPlain{{
    {"ç", 'c'}, {"Ç", 'c'}, {"ğ", 'g'}, {"Ğ", 'g'}, {"ı", 'i'}, {"İ", 'i'},
    {"ö", 'o'}, {"Ö", 'o'}, {"ş", 's'}, {"Ş", 's'}, {"ü", 'u'}, {"Ü", 'u'},
    {"â", 'a'}, {"Â", 'a'}, {"î", 'i'}, {"Î", 'i'}, {"û", 'u'}, {"Û", 'u'},
    {"ä", 'a'}, {"Ä", 'a'}, {"é", 'e'}, {"É", 'e'}, {"è", 'e'}, {"È", 'e'},
    {"ñ", 'n'}, {"Ñ", 'n'},
}};

// The name's letter these words begin with, '_' for none; how long it is there.
std::pair<char, std::size_t> Letter(std::string_view words) {
  const char c = words.front();
  if (c >= 'A' && c <= 'Z') return {static_cast<char>(c - 'A' + 'a'), 1};
  if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) return {c, 1};
  for (const auto& [letter, plain] : kPlain) {
    if (words.starts_with(letter)) return {plain, letter.size()};
  }
  return {'_', 1};
}

}  // namespace

std::string Identifier(std::string_view words, std::string_view prefix) {
  std::string name;
  while (!words.empty()) {
    const auto [letter, size] = Letter(words);
    words.remove_prefix(size);
    if (letter != '_' || (!name.empty() && name.back() != '_')) name += letter;
  }
  if (!name.empty() && name.back() == '_') name.pop_back();
  if (!name.empty() && name.front() <= '9') name.insert(0, prefix);
  return name;
}

}  // namespace gps
