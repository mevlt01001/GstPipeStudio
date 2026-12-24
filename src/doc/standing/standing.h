// standing.h – how what is in front is just then, in a word and in a sentence.
// Secret: which of several things that are so is told, and the words. The top
// bar has the word, the strip below the canvas the sentence.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_STANDING_STANDING_H_
#define GPS_DOC_STANDING_STANDING_H_

#include <optional>
#include <string>
#include <vector>

#include "commands/commands.h"
#include "doc/problems/problems.h"
#include "engine/api/api.h"

namespace gps::doc {

enum class Tone { kQuiet, kGood, kLive, kWarning, kError };

struct Standing {
  Tone tone = Tone::kQuiet;
  std::string word;      // "Checked", "2 problems"; "": nothing to say
  std::string sentence;  // one line, whatever its length
  bool can_cancel = false;
  bool check_first = false;  // pressing Check is what comes next
};

struct Facts {
  commands::State state;
  std::vector<Problem> problems;  // of the last check, or run
  bool held = false;  // from somewhere else: not checked before it is asked
  bool slow_start = false;  // the check waits for an element to start
  double running_ms = 0;    // how long the run plays
  bool stopping = false;    // it was asked to stop
  std::optional<engine::RunResult> ended;  // the last run, of this pipeline
  std::string work;  // what else is at work: "Exporting"; "": nothing
};

Standing StandingOf(const Facts& facts);

// Of an element of one's own, in its studio.
struct ElementFacts {
  int errors = 0;
  int warnings = 0;
  std::string first;      // the first of them, in words
  std::string unchecked;  // why the compiler could not look; "": it could
  bool building = false;
  bool checking = false;
};
Standing StandingOf(const ElementFacts& facts);

std::string ClockOf(double ms);  // "0:42", "1:05:09"

}  // namespace gps::doc

#endif  // GPS_DOC_STANDING_STANDING_H_
