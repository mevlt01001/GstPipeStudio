// main.cc – gps-monitor: runs a .conf and tells what flows through it, with
// v2's contract (docs/v3/step3-metrics-import.md §1.1).
//   gps-monitor <pipeline.conf> [--timeout-ms N] [--gst-*]
// One JSON sample per line on stdout while it runs, the run's result as the
// last line; logs on stderr. Exit: 0 eos/interrupted/timeout, 1 error/refused,
// 2 usage, a bad file, or GStreamer cannot start. A gate: it reads arguments,
// wires the modules and turns their answer into an exit code; it holds no rule.
// SPDX-License-Identifier: MIT
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <variant>
#include <vector>

#include "doc/planning/planning.h"
#include "engine/local/local.h"
#include "engine/policy/policy.h"
#include "gst/base/init.h"
#include "os/cli/cli.h"
#include "os/files/files.h"
#include "wire/wire.h"

namespace {

using namespace gps;

const char* const kUsage = "gps-monitor <pipeline.conf> [--timeout-ms N]";

void logLine(const std::string& line) {
  std::fprintf(stderr, "%s\n", line.c_str());
}

int usage(os::JsonOut& out, const std::string& message) {
  logLine(message);
  out.line(wire::toJson(wire::ErrorReply{message}));
  return 2;
}

struct Print : engine::RunObserver {
  explicit Print(os::JsonOut& out) : out(out) {}
  os::JsonOut& out;
  void log(const std::string& line) override { logLine(line); }
  void sample(const engine::MetricsSample& s) override {
    out.line(wire::toJson(s));
  }
  void finished(const engine::RunResult&) override {}
};

}  // namespace

int main(int argc, char** argv) {
  os::JsonOut out;
  std::string why;
  if (!gst::init(&argc, &argv, &why)) {
    logLine("GStreamer cannot start: " + why);
    return 2;
  }

  const std::vector<std::string> args(argv + 1, argv + argc);
  engine::RunOptions options;
  options.measure = true;
  std::string path;
  for (size_t i = 0; i < args.size(); ++i) {
    if (args[i] == "--timeout-ms") {
      if (i + 1 >= args.size())
        return usage(out, "--timeout-ms needs a number of milliseconds");
      const auto ms = engine::policy::timeoutFromText(args[++i]);
      if (auto* bad = std::get_if<std::string>(&ms)) return usage(out, *bad);
      options.timeoutMs = std::get<long>(ms);
    } else if (path.empty() && args[i].rfind("--", 0) != 0) {
      path = args[i];
    } else {
      return usage(out, kUsage);
    }
  }
  if (path.empty()) return usage(out, kUsage);

  const char* library =
      std::getenv("GPS_TEMPLATE_PATH");  // the process's own setting: read
                                         // here, passed down
  const auto planned =
      doc::planOfFile(path, os::pathList(library ? library : ""));
  if (auto* bad = std::get_if<std::string>(&planned)) return usage(out, *bad);

  os::catchStopSignals(engine::policy::kStopForceKillMs);
  engine::LocalEngine engine;
  engine::RunHandle handle = engine.run(std::get<model::Plan>(planned), {},
                                        options, std::make_shared<Print>(out));
  const engine::RunResult result =
      handle.waitUntil(os::stopRequested, engine::policy::kStopPollMs);
  out.line(wire::toJson(result));
  using End = engine::RunResult::End;
  return result.end == End::Error || result.end == End::Refused ? 1 : 0;
}
