// mismatch.h – why two formats do not meet, and which element makes them.
// Secret: which fields of a format decide, how each is said in a few words, and
// what turns one into the other.
// SPDX-License-Identifier: MIT
#ifndef GPS_MODEL_MISMATCH_MISMATCH_H_
#define GPS_MODEL_MISMATCH_MISMATCH_H_

#include <string>
#include <vector>

#include "model/caps/caps.h"

namespace gps::model {

struct Mismatch {
  std::string given, asked;  // "I420" and "RGB"; "raw video" and "H.264"
  // The factories that make what is asked of what is given, the usual one
  // first; none: no element does.
  std::vector<std::string> between;
};

// given: what comes out before the link; asked: what the other side takes. Of
// each the closest two are compared. Where nothing keeps them apart, given and
// asked are empty.
Mismatch MismatchOf(const std::vector<CapsStructure>& given,
                    const std::vector<CapsStructure>& asked);

// "videoscale_5 gives I420, but fakesink_6 takes only RGB. Put videoconvert
// between them." taker: "" when the link itself asks for it. as_asked: the link
// has caps too, and what is given is what they ask for.
std::string Sentence(const Mismatch& mismatch, const std::string& giver,
                     const std::string& taker, bool as_asked = false);

}  // namespace gps::model

#endif  // GPS_MODEL_MISMATCH_MISMATCH_H_
