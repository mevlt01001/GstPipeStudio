// search.h – how well a thing fits the words that are typed.
// Secret: what counts more: the name's beginning, the name, the plain words
// said of it, its description; and that what one meets every day comes before
// what fits as well.
// SPDX-License-Identifier: MIT
#ifndef GPS_SEARCH_SEARCH_H_
#define GPS_SEARCH_SEARCH_H_

#include <optional>
#include <string>
#include <string_view>

namespace gps::search {

// Something that can be looked for.
struct Thing {
  std::string_view name;   // "v4l2src", "Save as…"
  std::string_view words;  // plain ones, and those one would type for it
  std::string_view about;  // what else is said of it
  bool everyday = false;
};

// Typed words, all of which a thing must have; case does not matter.
class Typed {
 public:
  explicit Typed(std::string_view text);
  bool empty() const { return text_.empty(); }
  // The smaller the better, 0 the best; nullopt: it does not fit. With nothing
  // typed everything fits as well.
  std::optional<int> Rank(const Thing& thing) const;

 private:
  std::string text_;  // in small letters, one blank between the words
};

}  // namespace gps::search

#endif  // GPS_SEARCH_SEARCH_H_
