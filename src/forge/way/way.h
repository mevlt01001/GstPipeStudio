// way.h – a buffer's way through a custom element, told step by step.
// Secret (C64): how each kind's way is told: what the locked parts do before
// and after the work, and the words each line of the script becomes, for
// someone who has never made an element.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_FORGE_WAY_WAY_H_
#define GPS_V3_FORGE_WAY_WAY_H_

#include <string>
#include <string_view>
#include <vector>

#include "forge/spec/spec.h"

namespace gps::forge {

struct WayStep {
  std::string title;  // "For each pixel"
  std::string about;  // more of it, or the script's own line; may be ""
  int line = 0;       // the script's; 0: a locked part does it, or C++
  int depth = 0;      // how many loops and ifs it stands in
};

// From the input (or, for a source, from nothing) to the output. script: the
// work's; "" when the work is written in C++, which is one step.
// Lines that cannot be read are left out.
std::vector<WayStep> WayOf(const Spec& spec, std::string_view script);

}  // namespace gps::forge

#endif  // GPS_V3_FORGE_WAY_WAY_H_
