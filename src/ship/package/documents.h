// documents.h – ship.package's own part: what the package's user reads.
// SPDX-License-Identifier: MIT
#ifndef GPS_SHIP_PACKAGE_DOCUMENTS_H_
#define GPS_SHIP_PACKAGE_DOCUMENTS_H_

#include <string>

#include "doc/privacy/privacy.h"
#include "model/plan/plan.h"
#include "ship/manifest/manifest.h"

namespace gps::ship {

// The plan as others may see it, and what is private in it.
doc::Shareable ShownOf(const model::Plan& plan);
Manifest VisibleManifest(Manifest m, const doc::Shareable& shown);
// INTEGRATION.md: no parameter's default tells what is private.
std::string GuideText(const Manifest& manifest, const doc::Shareable& shown);
std::string ExampleText(const std::string& name);  // example_host.cpp

}  // namespace gps::ship

#endif  // GPS_SHIP_PACKAGE_DOCUMENTS_H_
