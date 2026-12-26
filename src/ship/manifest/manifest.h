// manifest.h – what a packaged pipeline says about itself: its name, its
// parameters, its open ports.
// Secret: the text it is embedded as. ship.package writes it into the module it
// builds; ship.module, inside that module, reads it back.
// SPDX-License-Identifier: MIT
#ifndef GPS_SHIP_MANIFEST_MANIFEST_H_
#define GPS_SHIP_MANIFEST_MANIFEST_H_

#include <optional>
#include <set>
#include <string>
#include <vector>

namespace gps::ship {

struct Param {
  enum class Type { kString, kBool, kInt64, kDouble };
  std::string name, element, property, default_value;
  Type type = Type::kString;
};

struct Port {  // a pad of the pipeline's nothing inside is linked to; the host
               // program uses it
  std::string name, element, pad;
  bool is_src =
      false;         // the host takes frames from it; otherwise it gives them
  std::string caps;  // what the pad's template accepts
};

struct Manifest {
  std::string name, version, description;
  std::vector<Param> params;
  std::vector<Port> ports;
};

// The element factories needed by the pipeline, including bundled plugins.
std::string Dependencies(const std::set<std::string>& factories);

std::string ToJson(const Manifest& manifest);
std::optional<Manifest> ManifestOf(
    const std::string& json);  // nullopt: not a manifest

const char* NameOf(Param::Type type);  // "string", "bool", "int64", "double"

}  // namespace gps::ship

#endif  // GPS_SHIP_MANIFEST_MANIFEST_H_
