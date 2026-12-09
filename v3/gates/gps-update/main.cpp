// main.cpp – gps-update: validates a .conf with v2's contract (tests/cli/cli_update_test.py is its acceptance test).
//   gps-update <plan.conf> [--timeout-ms N] [--gst-*]
// One JSON line on stdout, always a result (exit 0), even for a file that cannot be read; logs on stderr.
// Exit 2: usage, or GStreamer cannot start. SIGINT and SIGTERM cancel the validation (status error).
// A gate: it reads arguments, wires the modules and prints their answer; it holds no rule.
#include <cstdio>
#include <cstdlib>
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

const char* const kUsage = "gps-update <plan.conf> [--timeout-ms N]";

void logLine(const std::string& line) { std::fprintf(stderr, "%s\n", line.c_str()); }

int usage(os::JsonOut& out, const std::string& message) {
    logLine(message);
    out.line(wire::toJson(wire::ErrorReply{message}));
    return 2;
}

// A file that cannot be validated is still a result: the work was done, the answer is "error".
int failed(os::JsonOut& out, const std::string& message) {
    logLine(message);
    engine::Report r;
    r.status = engine::Report::Status::Error;
    r.message = message;
    out.line(wire::toJson(r));
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    os::JsonOut out;
    std::string why;
    if (!gst::init(&argc, &argv, &why)) {
        logLine("GStreamer cannot start: " + why);
        return 2;
    }

    std::vector<std::string> args(argv + 1, argv + argc);
    engine::ValidateOptions options;
    options.log = logLine;
    std::string path;
    for (size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--timeout-ms") {
            if (i + 1 >= args.size()) return usage(out, "--timeout-ms needs a number of milliseconds");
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

    const auto text = os::readFile(path);
    if (!text) return failed(out, path + ": cannot read " + path);
    const char* library = std::getenv("GPS_TEMPLATE_PATH");  // the process's own setting: read here, passed down
    auto planned = doc::planOfConf(*text, os::folderOf(path), os::pathList(library ? library : ""));
    if (auto* bad = std::get_if<std::string>(&planned)) return failed(out, path + ": " + *bad);

    os::catchStopSignals(engine::policy::kStopForceKillMs);
    engine::LocalEngine engine;
    const engine::CancelToken cancel(os::stopRequested);
    out.line(wire::toJson(engine.validate(std::get<model::Plan>(planned), options, cancel)));
    return 0;
}
