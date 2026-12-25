// main.cc – gps-run: runs a .conf for real.
//   gps-run <pipeline.conf> [<parameter>=<value> ...] [--timeout-ms N] [--json]
//           [--gst-*]
// One JSON line on stdout, or words for a person; logs on stderr. Exit: 0 eos,
// 1 error/timeout/interrupted/a file that makes no pipeline, 2 usage or a file
// that cannot be read, 3 refused. SIGINT and SIGTERM end the run with EOS so
// files are finished; it is cut off after engine.policy's forced end. It reads
// arguments, wires the modules and turns their answer into an exit code; it
// holds no rule.
// SPDX-License-Identifier: MIT
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <variant>
#include <vector>

#include "doc/answer/answer.h"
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
               [--json]

Plays a pipeline. Ctrl+C ends it, and the files it writes are finished.

<parameter>=<value>   A value for one of its parameters
--timeout-ms <N>      Ends it after this long
--json                The answer for a program, in a terminal too

In a terminal the answer is in words; a program that reads it gets one line of
JSON on stdout. The log of what happens meanwhile is on stderr; in a terminal
it is left out, and 2> log.txt keeps it.
Exit: 0 played to its end, 1 failed or stopped, also when the file holds no
pipeline, 2 wrong arguments or a file that cannot be read, 3 it is not complete.
)";

const char* const kUsage =
    "gps-run <pipeline.conf> [<parameter>=<value> ...] [--timeout-ms N] "
    "[--json]";

int Usage(os::JsonOut& out, const std::string& message) {
  out.Log(message);
  out.Line(out.ForPerson() ? message : wire::ToJson(wire::ErrorReply{message}));
  return 2;
}

std::string Words(const os::JsonOut& out, const engine::RunResult& result) {
  return out.ForPerson() ? doc::Said(result) : wire::ToJson(result);
}

void Answer(os::JsonOut& out, const engine::RunResult& result) {
  out.Line(Words(out, result));
}

// There is no plan to play. The answer is a result too, for whoever reads its
// status.
void Failed(os::JsonOut& out, const std::string& message) {
  out.Log(message);
  Answer(out, {engine::RunResult::End::kError, message, "", 0});
}

int ExitCode(const engine::RunResult& result) {
  using End = engine::RunResult::End;
  return result.end == End::kEos ? 0 : result.end == End::kRefused ? 3 : 1;
}

struct Logged : engine::RunObserver {
  explicit Logged(os::JsonOut& out) : out(out) {}
  os::JsonOut& out;
  bool told = false;
  void Log(const std::string& line) override {
    os::StillEnding();
    out.Log(line);
  }
  // A person who waits for a picture that never comes hears why, once.
  void Sample(const engine::MetricsSample& sample) override {
    if (told || !out.ForPerson() || sample.silence.message.empty()) return;
    told = true;
    out.Line(sample.silence.message);
  }
  void Ending(const engine::RunResult& result) override {
    os::AnswerFound(out, Words(out, result), ExitCode(result),
                    engine::policy::kStopForceKillMs);
  }
  void Finished(const engine::RunResult&) override {}
};

}  // namespace

int main(int argc, char** argv) {
  if (os::Answered(argc, argv, kHelp, gst::LibraryVersion())) return 0;
  os::JsonOut out(&argc, argv);
  std::string why;
  if (!gst::Init(&argc, &argv, &why)) {
    std::fprintf(stderr, "GStreamer cannot start: %s\n", why.c_str());
    return 2;
  }
  gst::NameWindows("GstPipeStudio");
  gst::ScanPlugins(forge::Binaries(os::places().plugins));  // the user's own

  // Arguments: --timeout-ms N anywhere, name=value parameters, one file.
  std::vector<std::string> args(argv + 1, argv + argc);
  engine::RunOptions options;
  options.measure = true;  // else nobody knows what never came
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
    const bool named = why->find(path) != std::string::npos;
    Failed(out, named ? *why : path + ": " + *why);
    return os::ReadFile(path) ? 1 : 2;
  }
  const model::Plan& plan = std::get<model::Plan>(planned);
  if (auto e = model::CheckValues(plan, values)) return Usage(out, e->message);

  // The run.
  os::CatchStopSignals(engine::policy::kStopForceKillMs);
  os::ForceEndSays(out, Words(out, engine::Hangs()));
  if (options.timeout_ms > 0) {  // also while an element blocks at its start
    os::ForceEndIn(options.timeout_ms + engine::policy::kStopForceKillMs);
  }
  engine::LocalEngine engine;
  if (out.ForPerson()) {
    out.Line("Running " + path + ". Ctrl+C ends it.");
  }
  engine::RunHandle handle =
      engine.Run(plan, values, options, std::make_shared<Logged>(out));
  bool told = !out.ForPerson();
  const engine::RunResult result = handle.WaitUntil(
      [&] {
        const bool stop = os::StopRequested();
        if (stop && !told) {
          out.Line(
              "Ending: what it writes is finished first. Ctrl+C again ends it "
              "at once.");
        }
        told = told || stop;
        return stop;
      },
      engine::policy::kStopPollMs);
  return os::LastLine(out, Words(out, result), ExitCode(result),
                      engine::policy::kStopForceKillMs);
}
