// badge.h – whether a factory gets the NVIDIA badge in listings.
// Secret (C12, the badge part): the rule, a name prefix. Only a display badge:
// nothing in v3 behaves differently because of it (docs/v3/module-guide.md §3).
// DeepStream's SDK, NVMM and driver checks are step 4's nvidia modules.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_NVIDIA_BADGE_BADGE_H_
#define GPS_V3_NVIDIA_BADGE_BADGE_H_

#include <string>

namespace gps::nvidia {

bool badge(const std::string& plugin, const std::string& factory);

}  // namespace gps::nvidia

#endif  // GPS_V3_NVIDIA_BADGE_BADGE_H_
