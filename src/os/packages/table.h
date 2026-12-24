// table.h – the elements that each of Ubuntu's packages brings.
// One row per package, its names between spaces and line ends:
//   <package>: <element> …            every release has them
//   <package>/<release>: <element> …  only that one does
// SPDX-License-Identifier: MIT
#ifndef GPS_OS_PACKAGES_TABLE_H_
#define GPS_OS_PACKAGES_TABLE_H_

namespace gps::os {

extern const char* const kElementsOfUbuntu;

}  // namespace gps::os

#endif  // GPS_OS_PACKAGES_TABLE_H_
