// main.cc – gps-monitor: runs a .conf and tells what flows through it, with
// v2's contract (docs/v3/step3-metrics-import.md §1.1).
//   gps-monitor <pipeline.conf> [--timeout-ms N] [--gst-*]
// One JSON sample per line on stdout while it runs, the run's result as the
// last line; logs on stderr. Exit: 0 eos/interrupted/timeout, 1 error/refused,
// 2 usage, a bad file, or GStreamer cannot start. A gate: it reads arguments,
// wires the modules and turns their answer into an exit code; it holds no rule.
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
    R"(Usage: gps-monitor <pipeline.conf> [--timeout-ms <N>]

Plays a pipeline and measures every element while it plays: how long it takes,
what waits, what is dropped. Ctrl+C ends it.

--timeout-ms <N>   Ends it after this long

One line of JSON on stdout for each measurement, and one for how it ended; the
log is on stderr.
Exit: 0 ended or stopped, 1 failed, 2 wrong arguments or a bad file.
)";

const char* const kUsage = "gps-monitor <pipeline.conf> [--timeout-ms N]";

void LogLine(const std::string& line) {
  std::fprintf(stderr, "%s\n", line.c_str());
}

int Usage(os::JsonOut& out, const std::string& message) {
  LogLine(message);
  out.Line(wire::ToJson(wire::ErrorReply{message}));
  return 2;
}

struct Print : engine::RunObserver {
  explicit Print(os::JsonOut& out) : out(out) {}
  os::JsonOut& out;
  void Log(const std::string& line) override { LogLine(line); }
  void Sample(const engine::MetricsSample& s) override {
    out.Line(wire::ToJson(s));
  }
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

  const std::vector<std::string> args(argv + 1, argv + argc);
  engine::RunOptions options;
  options.measure = true;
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
  const auto planned =
      doc::PlanOfFile(path, os::PathList(library ? library : ""));
  if (auto* bad = std::get_if<std::string>(&planned)) return Usage(out, *bad);

  os::CatchStopSignals(engine::policy::kStopForceKillMs);
  engine::LocalEngine engine;
  engine::RunHandle handle = engine.Run(std::get<model::Plan>(planned), {},
                                        options, std::make_shared<Print>(out));
  const engine::RunResult result =
      handle.WaitUntil(os::StopRequested, engine::policy::kStopPollMs);
  out.Line(wire::ToJson(result));
  using End = engine::RunResult::End;
  return result.end == End::kError || result.end == End::kRefused ? 1 : 0;
}
