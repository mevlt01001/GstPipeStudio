// main.cc – gps-update: validates a .conf with v2's contract
// (tests/cli/cli_update_test.py is its acceptance test).
//   gps-update <plan.conf> [--timeout-ms N] [--gst-*]
// One JSON line on stdout, always a result (exit 0), even for a file that
// cannot be read; logs on stderr. Exit 2: usage, or GStreamer cannot start.
// SIGINT and SIGTERM cancel the validation (status error). A gate: it reads
// arguments, wires the modules and prints their answer; it holds no rule.
// SPDX-License-Identifier: MIT
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <variant>
#include <vector>

#include "doc/planning/planning.h"
#include "engine/api/api.h"
#include "engine/local/local.h"
#include "engine/policy/policy.h"
#include "forge/store/store.h"
#include "gst/base/init.h"
#include "model/plan/plan.h"
#include "os/cli/cli.h"
#include "os/files/files.h"
#include "os/places/places.h"
#include "wire/wire.h"

namespace {

namespace doc = gps::doc;
namespace engine = gps::engine;
namespace forge = gps::forge;
namespace gst = gps::gst;
namespace model = gps::model;
namespace os = gps::os;
namespace wire = gps::wire;

const char* const kHelp =
    R"(Usage: gps-update <pipeline.conf> [--timeout-ms <N>]

Checks a pipeline without showing anything: that every part is there and fits
the next, and what flows between them.

--timeout-ms <N>   How long all of it may take. Without it the elements get 10
                   minutes to start, as one that loads a model needs the first
                   time, and then 10 seconds for the first buffers

The answer is one line of JSON on stdout; what happens meanwhile is on stderr.
Exit: 0 checked, also when it found a problem; 2 wrong arguments.
)";

const char* const kUsage = "gps-update <plan.conf> [--timeout-ms N]";

void LogLine(const std::string& line) {
  std::fprintf(stderr, "%s\n", line.c_str());
}

int Usage(os::JsonOut& out, const std::string& message) {
  LogLine(message);
  out.Line(wire::ToJson(wire::ErrorReply{message}));
  return 2;
}

// A file that cannot be validated is still a result: the work was done, the
// answer is "error".
int Failed(os::JsonOut& out, const std::string& message) {
  LogLine(message);
  engine::Report r;
  r.status = engine::Report::Status::kError;
  r.message = message;
  out.Line(wire::ToJson(r));
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  if (os::Helped(argc, argv, kHelp)) return 0;
  os::JsonOut out;
  std::string why;
  if (!gst::Init(&argc, &argv, &why)) {
    LogLine("GStreamer cannot start: " + why);
    return 2;
  }
  gst::ScanPlugins(forge::Binaries(os::places().plugins));  // the user's own

  std::vector<std::string> args(argv + 1, argv + argc);
  engine::ValidateOptions options;
  options.log = LogLine;
  std::string path;
  for (size_t i = 0; i < args.size(); ++i) {
    if (args[i] == "--timeout-ms") {
      if (i + 1 >= args.size()) {
        return Usage(out, "--timeout-ms needs a number of milliseconds");
      }
      const auto ms = engine::policy::TimeoutFromText(args[++i]);
      if (auto* bad = std::get_if<std::string>(&ms)) return Usage(out, *bad);
      options.timeout_ms = std::get<std::int64_t>(ms);
    } else if (path.empty() && args[i].rfind("--", 0) != 0) {
      path = args[i];
    } else {
      return Usage(out, kUsage);
    }
  }
  if (path.empty()) return Usage(out, kUsage);

  const char* library =
      std::getenv("GPS_TEMPLATE_PATH");  // the process's own setting: read
                                         // here, passed down
  auto planned = doc::PlanOfFile(path, os::PathList(library ? library : ""));
  if (auto* bad = std::get_if<std::string>(&planned)) {
    return Failed(out, path + ": " + *bad);
  }

  os::CatchStopSignals(engine::policy::kStopForceKillMs);
  engine::LocalEngine engine;
  const engine::CancelToken cancel(os::StopRequested);
  out.Line(wire::ToJson(
      engine.Validate(std::get<model::Plan>(planned), options, cancel)));
  return 0;
}
