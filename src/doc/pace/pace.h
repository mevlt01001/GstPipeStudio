// pace.h – how each box of a running pipeline keeps up.
// Secret: over how long a number is evened out to be read, what is told of a
// box that several elements are drawn in (the one that works longest), and
// which share of the time between two pictures an element needs.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_PACE_PACE_H_
#define GPS_DOC_PACE_PACE_H_

#include <map>
#include <string>

#include "doc/trend/trend.h"

namespace gps::doc {

struct Pace {
  std::string works = "–";  // "6.1 ms", "waits 210 ms"; "–": not known
  std::string rate;         // "25 /s"; "": not known
  double share = -1;  // of the time between two pictures: 1 is all of it, it
                      // holds the others up; negative: not known
  bool operator==(const Pace&) const = default;
};

// By box. owners: element -> its box; one not there is its own box.
std::map<std::string, Pace> PacesOf(
    const Trend& trend, const std::map<std::string, std::string>& owners);
std::string PaceHelp();  // what the numbers mean

// What a run is held up by, for whoever finds that out: one sentence, what to
// do about it, and where. Nothing is wrong when text is "".
struct Finding {
  std::string text;
  std::string advice;
  std::string element;
  bool operator==(const Finding&) const = default;
};

}  // namespace gps::doc

#endif  // GPS_DOC_PACE_PACE_H_
