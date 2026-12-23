// badge.h – whether a factory gets the NVIDIA badge in listings.
// Secret: the rule, a name prefix. Only a display badge: nothing behaves
// differently because of it.
// SPDX-License-Identifier: MIT
#ifndef GPS_NVIDIA_BADGE_BADGE_H_
#define GPS_NVIDIA_BADGE_BADGE_H_

#include <string>

namespace gps::nvidia {

bool Badge(const std::string& plugin, const std::string& factory);

}  // namespace gps::nvidia

#endif  // GPS_NVIDIA_BADGE_BADGE_H_
