// main.cpp – gps-run: runs a .conf for real, with v2's contract (tests/cli/cli_run_test.py is its acceptance test).
//   gps-run <plan.conf> [name=value ...] [--timeout-ms N] [--gst-*]
// One JSON line on stdout; logs on stderr. Exit: 0 eos, 1 error/timeout/interrupted/bad file, 2 usage, 3 refused.
// SIGINT and SIGTERM end the run with EOS so files are finished; it is cut off after engine.policy's forced end.
// A gate: it reads arguments, wires the modules and turns their answer into an exit code; it holds no rule.
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <variant>

#include "doc/planning/planning.h"
#include "engine/local/local.h"
#include "engine/policy/policy.h"
#include "gst/base/init.h"
#include "os/cli/cli.h"
#include "os/files/files.h"
#include "wire/wire.h"

namespace {

using namespace gps;

const char* const kUsage = "gps-run <plan.conf> [name=value ...] [--timeout-ms N]";

void logLine(const std::string& line) { std::fprintf(stderr, "%s\n", line.c_str()); }

int usage(os::JsonOut& out, const std::string& message) {
    logLine(message);
    out.line(wire::toJson(wire::ErrorReply{message}));
    return 2;
}

int failed(os::JsonOut& out, const std::string& message) {
    logLine(message);
    out.line(wire::toJson(engine::RunResult{engine::RunResult::End::Error, message, "", 0}));
    return 1;
}

struct Stderr : engine::RunObserver {
    std::atomic<bool> done{false};
    void log(const std::string& line) override { logLine(line); }
    void finished(const engine::RunResult&) override { done = true; }
};

}  // namespace

int main(int argc, char** argv) {
    os::JsonOut out;
    std::string why;
    if (!gst::init(&argc, &argv, &why)) {
        logLine("GStreamer cannot start: " + why);
        return 2;
    }

    // Arguments: --timeout-ms N anywhere, name=value parameters, one file.
    std::vector<std::string> args(argv + 1, argv + argc);
    engine::RunOptions options;
    std::string path;
    model::ParamValues values;
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];
        if (a == "--timeout-ms") {
            if (i + 1 >= args.size()) return usage(out, "--timeout-ms needs a number of milliseconds");
            const auto ms = engine::policy::timeoutFromText(args[i + 1]);
            if (auto* why = std::get_if<std::string>(&ms)) return usage(out, *why);
            options.timeoutMs = std::get<long>(ms);
            ++i;
        } else if (const size_t eq = a.find('='); eq != std::string::npos && eq > 0 && a.rfind("--", 0) != 0) {
            values[a.substr(0, eq)] = a.substr(eq + 1);
        } else if (path.empty() && a.rfind("--", 0) != 0) {
            path = a;
        } else {
            return usage(out, kUsage);
        }
    }
    if (path.empty()) return usage(out, kUsage);

    // The document, its plan, its parameters.
    const auto text = os::readFile(path);
    if (!text) return failed(out, path + ": cannot read " + path);
    const char* library = std::getenv("GPS_TEMPLATE_PATH");  // the process's own setting: read here, passed down
    auto planned = doc::planOfConf(*text, os::folderOf(path), os::pathList(library ? library : ""));
    if (auto* why = std::get_if<std::string>(&planned)) return failed(out, path + ": " + *why);
    const model::Plan& plan = std::get<model::Plan>(planned);
    if (auto e = model::checkValues(plan, values)) return usage(out, e->message);

    // The run.
    os::catchStopSignals(engine::policy::kStopForceKillMs);
    engine::LocalEngine engine;
    auto observer = std::make_shared<Stderr>();
    engine::RunHandle handle = engine.run(plan, values, options, observer);
    bool asked = false;
    while (!observer->done) {
        if (os::stopRequested() && !asked) {
            handle.stop();
            asked = true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    const engine::RunResult result = handle.wait();
    out.line(wire::toJson(result));
    using End = engine::RunResult::End;
    return result.end == End::Eos ? 0 : result.end == End::Refused ? 3 : 1;
}
