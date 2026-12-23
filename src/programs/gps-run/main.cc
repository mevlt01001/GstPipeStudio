// main.cc – gps-run: runs a .conf for real, with v2's contract
// (tests/cli/cli_run_test.py is its acceptance test).
//   gps-run <plan.conf> [name=value ...] [--timeout-ms N] [--gst-*]
// One JSON line on stdout; logs on stderr. Exit: 0 eos, 1
// error/timeout/interrupted/bad file, 2 usage, 3 refused. SIGINT and SIGTERM
// end the run with EOS so files are finished; it is cut off after
// engine.policy's forced end. A gate: it reads arguments, wires the modules and
// turns their answer into an exit code; it holds no rule.
// SPDX-License-Identifier: MIT
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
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
    R"(Usage: gps-run <pipeline.conf> [<parameter>=<value> ...] [--timeout-ms <N>]

Plays a pipeline. Ctrl+C ends it, and the files it writes are finished.

<parameter>=<value>   A value for one of its parameters
--timeout-ms <N>      Ends it after this long

The answer is one line of JSON on stdout; what happens meanwhile is on stderr.
Exit: 0 played to its end, 1 failed or stopped, 2 wrong arguments, 3 it is not
complete.
)";

const char* const kUsage =
    "gps-run <plan.conf> [name=value ...] [--timeout-ms N]";

void LogLine(const std::string& line) {
  std::fprintf(stderr, "%s\n", line.c_str());
}

int Usage(os::JsonOut& out, const std::string& message) {
  LogLine(message);
  out.Line(wire::ToJson(wire::ErrorReply{message}));
  return 2;
}

int Failed(os::JsonOut& out, const std::string& message) {
  LogLine(message);
  out.Line(wire::ToJson(
      engine::RunResult{engine::RunResult::End::kError, message, "", 0}));
  return 1;
}

struct Stderr : engine::RunObserver {
  void Log(const std::string& line) override { LogLine(line); }
  void Finished(const engine::RunResult&) override {}
};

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

  // Arguments: --timeout-ms N anywhere, name=value parameters, one file.
  std::vector<std::string> args(argv + 1, argv + argc);
  engine::RunOptions options;
  std::string path;
  model::ParamValues values;
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string& a = args[i];
    if (a == "--timeout-ms") {
      if (i + 1 >= args.size()) {
        return Usage(out, "--timeout-ms needs a number of milliseconds");
      }
      const auto ms = engine::policy::TimeoutFromText(args[i + 1]);
      if (auto* why = std::get_if<std::string>(&ms)) return Usage(out, *why);
      options.timeout_ms = std::get<std::int64_t>(ms);
      ++i;
    } else if (const size_t eq = a.find('=');
               eq != std::string::npos && eq > 0 && a.rfind("--", 0) != 0) {
      values[a.substr(0, eq)] = a.substr(eq + 1);
    } else if (path.empty() && a.rfind("--", 0) != 0) {
      path = a;
    } else {
      return Usage(out, kUsage);
    }
  }
  if (path.empty()) return Usage(out, kUsage);

  // The document, its plan, its parameters.
  const char* library =
      std::getenv("GPS_TEMPLATE_PATH");  // the process's own setting: read
                                         // here, passed down
  auto planned = doc::PlanOfFile(path, os::PathList(library ? library : ""));
  if (auto* why = std::get_if<std::string>(&planned)) {
    return Failed(out, path + ": " + *why);
  }
  const model::Plan& plan = std::get<model::Plan>(planned);
  if (auto e = model::CheckValues(plan, values)) return Usage(out, e->message);

  // The run.
  os::CatchStopSignals(engine::policy::kStopForceKillMs);
  engine::LocalEngine engine;
  engine::RunHandle handle =
      engine.Run(plan, values, options, std::make_shared<Stderr>());
  const engine::RunResult result =
      handle.WaitUntil(os::StopRequested, engine::policy::kStopPollMs);
  out.Line(wire::ToJson(result));
  using End = engine::RunResult::End;
  return result.end == End::kEos ? 0 : result.end == End::kRefused ? 3 : 1;
}
