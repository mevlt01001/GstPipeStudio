// search.cc – see search.h.
// SPDX-License-Identifier: MIT
#include "search/search.h"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>

namespace gps::search {
namespace {

std::string Lower(std::string_view text) {
  std::string out(text);
  for (char& c : out) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return out;
}

// Letters, digits and blanks alone: "H.264" is found by h264, and the other way
// round.
std::string Plain(const std::string& text) {
  std::string out;
  std::ranges::copy_if(text, std::back_inserter(out), [](unsigned char c) {
    return std::isalnum(c) != 0 || c == ' ' || c >= 0x80;
  });
  return out;
}

enum class Found { kNo, kStart, kWord, kInside };  // where in a text

Found In(const std::string& text, const std::string& word) {
  Found best = Found::kNo;
  for (auto at = text.find(word); at != std::string::npos;
       at = text.find(word, at + 1)) {
    if (at == 0) return Found::kStart;
    if (std::isalnum(static_cast<unsigned char>(text[at - 1])) == 0) {
      best = Found::kWord;
    } else if (best == Found::kNo) {
      best = Found::kInside;
    }
  }
  return best;
}

// One word; the places it is found in, the most telling first.
std::optional<int> RankOf(const std::string& name, const std::string& words,
                          const std::string& about, bool everyday,
                          const std::string& word) {
  const Found in_name = In(name, word);
  const Found in_words = In(words, word);
  if (in_name == Found::kStart) return everyday ? 1 : 4;
  if (in_words == Found::kStart || in_words == Found::kWord) {
    return everyday ? 2 : 5;
  }
  if (in_name != Found::kNo) {
    return (everyday ? 3 : 5) + (in_name == Found::kInside ? 1 : 0);
  }
  const Found in_about = In(about, word);
  if (in_about == Found::kNo) {
    if (in_words == Found::kInside) return 8;
    return std::nullopt;
  }
  return in_about == Found::kInside ? 8 : 7;
}

}  // namespace

Typed::Typed(std::string_view text) {
  std::istringstream in(Lower(text));
  std::string word;
  while (in >> word) text_ += (text_.empty() ? "" : " ") + word;
}

std::optional<int> Typed::Rank(const Thing& thing) const {
  if (text_.empty()) return 0;
  const std::string name = Lower(thing.name);
  if (name == text_) return 0;
  const std::string words = Lower(thing.words);
  const std::string about = Lower(thing.about);
  int worst = 0;
  std::istringstream in(text_);
  std::string word;
  while (in >> word) {
    auto rank = RankOf(name, words, about, thing.everyday, word);
    if (const std::string plain = Plain(word); !rank && !plain.empty()) {
      rank = RankOf(Plain(name), Plain(words), Plain(about), thing.everyday,
                    plain);
    }
    if (!rank) return std::nullopt;
    worst = std::max(worst, *rank);
  }
  return worst;
}

}  // namespace gps::search
