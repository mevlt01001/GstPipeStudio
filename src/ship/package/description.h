// description.h – ship.package's own part: what a package will say about
// itself, found out from the catalog.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_SHIP_PACKAGE_DESCRIPTION_H_
#define GPS_V3_SHIP_PACKAGE_DESCRIPTION_H_

#include <string>
#include <variant>

#include "engine/api/api.h"
#include "ship/manifest/manifest.h"
#include "ship/package/package.h"

namespace gps::ship {

// Asks about the name and every element; the string says why the plan cannot be
// packaged.
std::variant<Manifest, std::string> Describe(engine::Catalog& catalog,
                                             const Order& order);

}  // namespace gps::ship

#endif  // GPS_V3_SHIP_PACKAGE_DESCRIPTION_H_
