// package.h – a pipeline made into a package: a shared library that other
// programs load.
// Secret: what is checked before, what is compiled, what the package's folder
// holds:
//   lib<name>.so, INTEGRATION.md, example_host.cpp, include/gps_runtime/,
//   src/pipeline.cpp, cpp/, python/, plugins/
// What the library does once loaded is ship.module's.
// SPDX-License-Identifier: MIT
#ifndef GPS_SHIP_PACKAGE_PACKAGE_H_
#define GPS_SHIP_PACKAGE_PACKAGE_H_

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "model/plan/plan.h"
#include "os/toolchain/toolchain.h"
#include "ship/manifest/manifest.h"
#include "wire/wire.h"

namespace gps::ship {

struct Order {
  std::string name;  // of the package, and of its GStreamer element
  std::string version, description;  // "": 0.1.0, and a sentence with the name
  model::Plan plan;
  std::map<std::string, std::string>
      modules;  // factory -> its plugin file, to go into the package if the
                // plan uses it
};

struct Places {        // absolute folders
  std::string kit;     // what a package is built with (ship/module/kit)
  std::string folder;  // where the package goes; made if it is not there
};

struct Package {
  std::string library, guide, example;  // files
  Manifest manifest;
  // What is private and can be read in the library, "the password in cam's
  // location" (doc.privacy). It is not in the guide.
  std::vector<std::string> readable;
};
// Says that to who made the package, and how to keep it out; "": there is none.
std::string Warning(const Package& package);

struct Outcome {
  std::optional<Package> package;
  std::string message;  // why there is none
  std::vector<os::Diagnostic>
      diagnostics;  // what the compiler said, also when it went well
};

// Blocks; line and stop as in os::build. Until everything is made and the
// library was seen to load, the folder is not touched; what else is in it
// stays.
Outcome package(engine::Catalog& catalog, const Order& order,
                const Places& places,
                const std::function<void(const std::string&)>& line,
                const std::function<bool()>& stop);
wire::ShipReply ReplyTo(const Outcome& outcome);  // as gps-ship answers

// A name package() takes, made of text (a file's name): lowercase letters,
// digits and "_"; "pipeline" in front when it would not start with a letter or
// would start with "gst".
std::string NameFor(std::string_view text);

// What is offered when a .conf is packaged: a name from its file's (NameFor),
// beside it; "pipeline" and no folder ("") when it is in no file.
struct Suggestion {
  std::string name;
  std::string folder;
};
Suggestion SuggestFor(const std::string& conf_path);

// What a package's INTEGRATION.md will say, without making one.
struct Guide {
  std::string text;
};
std::variant<Guide, std::string> GuideOf(
    engine::Catalog& catalog,
    const Order& order);  // the string: it cannot be packaged

}  // namespace gps::ship

#endif  // GPS_SHIP_PACKAGE_PACKAGE_H_
