// description.h – ship.package's own part: what a package will say about
// itself, found out from the catalog.
#pragma once

#include <string>
#include <variant>

#include "engine/api/api.h"
#include "ship/manifest/manifest.h"
#include "ship/package/package.h"

namespace gps::ship {

// Asks about the name and every element; the string says why the plan cannot be
// packaged.
std::variant<Manifest, std::string> describe(engine::Catalog& catalog,
                                             const Order& order);

}  // namespace gps::ship
