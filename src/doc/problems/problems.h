// problems.h – what is wrong with a pipeline, each thing once.
// Secret: which parts of a report tell of the same thing (a refused link, the
// pads it starves and the time that ran out waiting for it are one problem),
// what is only unfinished, which is told first, and the words for each.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_PROBLEMS_PROBLEMS_H_
#define GPS_DOC_PROBLEMS_PROBLEMS_H_

#include <optional>
#include <string>
#include <vector>

#include "doc/remedy/remedy.h"
#include "doc/session/session.h"
#include "engine/api/api.h"

namespace gps::doc {

struct Problem {
  std::string element;   // the plan's, where to look; "": the whole pipeline
  std::string text;      // what is wrong or what to do, one or two sentences
  std::string more;      // the engine's own words, when they say more; or ""
  bool is_error = true;  // false: only not finished
  std::optional<Remedy> remedy{};  // an edit that should help
  std::string command{};  // what a person types to get what is not installed
  std::string pad{};      // the output whose link it is about, PadText(); or ""
  bool operator==(const Problem&) const = default;

  std::string Line() const;  // "scale: cannot be linked to …", in one line
};

// Of a check. Errors come first; what is not finished only when there are
// none, but for the parts no source leads to.
std::vector<Problem> ProblemsOf(const Validation& validation);
// Of a run that ended because of one.
std::optional<Problem> ProblemOf(const engine::RunResult& ended);
int ErrorsIn(const std::vector<Problem>& problems);

}  // namespace gps::doc

#endif  // GPS_DOC_PROBLEMS_PROBLEMS_H_
