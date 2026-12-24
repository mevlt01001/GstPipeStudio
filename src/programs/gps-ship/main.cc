// main.cc – gps-ship: makes a .conf into a shared library for other programs.
//   gps-ship <pipeline.conf> <name> <folder> [--version <text>] [--description
//   <text>] [--plugins <folder>]
// --plugins: the custom elements' folder (gps-element's), otherwise the user's
// own; those the pipeline uses go into the package. One JSON line on stdout;
// the compiler's output and logs on stderr. Exit: 0 done, 1 not done, 2 usage.
// SIGINT and SIGTERM stop it; the folder is then as it was. It reads arguments,
// wires the modules and turns their answer into an exit code; it holds no rule.
// SPDX-License-Identifier: MIT
#include <cstdint>
#include <cstdio>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "doc/planning/planning.h"
#include "engine/supervisor/supervisor.h"
#include "forge/store/store.h"
#include "gst/base/init.h"
#include "model/plan/plan.h"
#include "os/cli/cli.h"
#include "os/files/files.h"
#include "os/places/places.h"
#include "ship/package/package.h"
#include "wire/wire.h"

namespace {

namespace doc = gps::doc;
namespace engine = gps::engine;
namespace forge = gps::forge;
namespace gst = gps::gst;
namespace model = gps::model;
namespace os = gps::os;
namespace ship = gps::ship;
namespace wire = gps::wire;

const char* const kHelp =
    R"(Usage: gps-ship <pipeline.conf> <name> <folder> [--version <text>]
                [--description <text>] [--plugins <folder>]

Makes a pipeline a shared library that a C++ program loads, with a guide.

<name>               The library's: lib<name>.so
<folder>             Where the library and INTEGRATION.md go
--plugins <folder>   Where your own elements are; otherwise your own folder.
                     Those the pipeline uses go with it

The answer is one line of JSON on stdout; what happens meanwhile is on stderr.
Exit: 0 made, 1 not made and the folder is as it was, 2 wrong arguments.
)";

const char* const kUsage =
    "gps-ship <pipeline.conf> <name> <folder> [--version <text>] "
    "[--description <text>] [--plugins <folder>]";
// How long stopping may take: the compiler 2 s, then the line on stdout.
constexpr std::int64_t kForceEndMs = 5000;

struct Reply {
  int exit = 0;
  std::string json;
};

Reply Usage() {
  std::fprintf(stderr, "%s\n", kUsage);
  return {2, wire::ToJson(wire::ErrorReply{kUsage})};
}

Reply Said(const ship::Outcome& outcome) {
  return {outcome.package ? 0 : 1, wire::ToJson(ship::ReplyTo(outcome))};
}

Reply answer(const std::vector<std::string>& arguments) {
  std::vector<std::string> words;
  std::map<std::string, std::string> options{
      {"--version", ""}, {"--description", ""}, {"--plugins", ""}};
  for (size_t i = 0; i < arguments.size(); ++i) {
    if (options.count(arguments[i]) && i + 1 < arguments.size()) {
      const std::string& option = arguments[i++];
      options[option] = arguments[i];
    } else if (arguments[i].rfind("--", 0) == 0) {
      return Usage();
    } else {
      words.push_back(arguments[i]);
    }
  }
  if (words.size() != 3) return Usage();

  const os::Places own = os::places();
  auto planned = doc::PlanOfFile(words[0], own.template_path);
  if (auto* why = std::get_if<std::string>(&planned)) {
    return Said({std::nullopt, words[0] + ": " + *why, {}});
  }
  ship::Order order{words[1],
                    options["--version"],
                    options["--description"],
                    std::move(std::get<model::Plan>(planned)),
                    {}};

  const std::string root = options["--plugins"].empty()
                               ? own.plugins
                               : os::AbsolutePath(options["--plugins"]);
  const engine::SupervisorOptions engine_options{own.worker,
                                                 {forge::Binaries(root)}};
  order.modules = forge::Store(root).InstalledModules();
  const ship::Places places{own.package_kit, os::AbsolutePath(words[2])};
  os::CatchStopSignals(kForceEndMs);
  engine::SupervisorEngine engine(engine_options);
  const ship::Outcome outcome = ship::package(
      engine, order, places,
      [](const std::string& line) {
        std::fprintf(stderr, "%s\n", line.c_str());
      },
      os::StopRequested);
  if (const std::string warning =
          outcome.package ? ship::Warning(*outcome.package) : "";
      !warning.empty()) {
    std::fprintf(stderr, "%s\n", warning.c_str());
  }
  return Said(outcome);
}

}  // namespace

int main(int argc, char** argv) {
  if (os::Answered(argc, argv, kHelp, gst::LibraryVersion())) return 0;
  os::JsonOut out;
  std::string why;
  if (!gst::Init(&argc, &argv, &why)) {  // doc.templates reads caps with it
    std::fprintf(stderr, "GStreamer cannot start: %s\n", why.c_str());
    return 2;
  }
  const Reply reply = answer(std::vector<std::string>(argv + 1, argv + argc));
  out.Line(reply.json);
  return reply.exit;
}
