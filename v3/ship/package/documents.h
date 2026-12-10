// documents.h – ship.package's own part: what the package's user reads.
#pragma once

#include <string>

#include "ship/manifest/manifest.h"

namespace gps::ship {

std::string guideText(const Manifest& manifest);             // INTEGRATION.md
std::string exampleText(const std::string& name);            // example_host.cpp

}  // namespace gps::ship
