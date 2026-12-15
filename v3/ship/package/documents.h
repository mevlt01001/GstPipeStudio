// documents.h – ship.package's own part: what the package's user reads.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_SHIP_PACKAGE_DOCUMENTS_H_
#define GPS_V3_SHIP_PACKAGE_DOCUMENTS_H_

#include <string>

#include "ship/manifest/manifest.h"

namespace gps::ship {

std::string guideText(const Manifest& manifest);   // INTEGRATION.md
std::string exampleText(const std::string& name);  // example_host.cpp

}  // namespace gps::ship

#endif  // GPS_V3_SHIP_PACKAGE_DOCUMENTS_H_
