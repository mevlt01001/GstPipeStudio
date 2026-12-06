// main.cpp – gps-run: runs a .conf for real, with v2's contract (tests/cli/cli_run_test.py is its acceptance test).
//   gps-run <plan.conf> [name=value ...] [--timeout-ms N] [--gst-*]
// One JSON line on stdout; logs on stderr. Exit: 0 eos, 1 error/timeout/interrupted/bad file, 2 usage, 3 refused.
// SIGINT and SIGTERM end the run with EOS so files are finished; it is cut off after engine.policy's forced end.
// A gate: it reads arguments, wires the modules and turns their answer into an exit code; it holds no rule.
#include <signal.h>
#include <sys/time.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <thread>
#include <variant>

#include "doc/conffile/conffile.h"
#include "doc/planning/planning.h"
#include "engine/local/local.h"
#include "engine/policy/policy.h"
#include "gst/base/init.h"
#include "wire/wire.h"

namespace {

using namespace gps;

const char* const kUsage = "gps-run <plan.conf> [name=value ...] [--timeout-ms N]";

// Plugins sometimes print to stdout. After this, fd 1 is stderr, and only json() reaches the real stdout.
class Output {
public:
    Output() {
        std::fflush(stdout);
        saved_ = dup(1);
        dup2(2, 1);
    }
    void json(const std::string& text) {
        const std::string line = text + "\n";
        for (size_t done = 0; done < line.size();) {
            const ssize_t n = write(saved_, line.data() + done, line.size() - done);
            if (n <= 0) break;
            done += static_cast<size_t>(n);
        }
    }

private:
    int saved_ = 1;
};

volatile sig_atomic_t g_stop = 0;

void onStop(int) {
    g_stop = 1;
    itimerval cut{};
    cut.it_value.tv_sec = engine::policy::kStopForceKillMs / 1000;
    cut.it_value.tv_usec = (engine::policy::kStopForceKillMs % 1000) * 1000;
    setitimer(ITIMER_REAL, &cut, nullptr);  // SIGALRM's default action ends the process
}

void logLine(const std::string& line) { std::fprintf(stderr, "%s\n", line.c_str()); }

int usage(Output& out, const std::string& message) {
    logLine(message);
    out.json(wire::toJson(wire::ErrorReply{message}));
    return 2;
}

int failed(Output& out, const std::string& message) {
    logLine(message);
    out.json(wire::toJson(engine::RunResult{engine::RunResult::End::Error, message, "", 0}));
    return 1;
}

struct Stderr : engine::RunObserver {
    std::atomic<bool> done{false};
    void log(const std::string& line) override { logLine(line); }
    void finished(const engine::RunResult&) override { done = true; }
};

}  // namespace

int main(int argc, char** argv) {
    Output out;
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
            char* end = nullptr;
            const long ms = std::strtol(args[i + 1].c_str(), &end, 10);
            if (*end != '\0' || !engine::policy::timeoutInRange(ms))
                return usage(out, "--timeout-ms: '" + args[i + 1] + "' is not valid, use a whole number from 1 to " +
                                      std::to_string(engine::policy::kMaxTimeoutMs));
            options.timeoutMs = ms;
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
    std::ifstream file(path, std::ios::binary);
    if (!file) return failed(out, path + ": cannot read " + path);
    std::stringstream text;
    text << file.rdbuf();
    auto read = doc::readConf(text.str());
    if (auto* e = std::get_if<doc::ConfError>(&read)) return failed(out, path + ": " + e->text());
    auto planned = doc::planOf(std::get<model::Graph>(read));
    if (auto* e = std::get_if<model::PlanError>(&planned)) return failed(out, path + ": " + e->message);
    const model::Plan& plan = std::get<model::Plan>(planned);
    if (auto e = model::checkValues(plan, values)) return usage(out, e->message);

    // The run.
    struct sigaction action {};
    action.sa_handler = onStop;
    sigaction(SIGINT, &action, nullptr);
    sigaction(SIGTERM, &action, nullptr);
    engine::LocalEngine engine;
    auto observer = std::make_shared<Stderr>();
    engine::RunHandle handle = engine.run(plan, values, options, observer);
    bool asked = false;
    while (!observer->done) {
        if (g_stop && !asked) {
            handle.stop();
            asked = true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    const engine::RunResult result = handle.wait();
    out.json(wire::toJson(result));
    using End = engine::RunResult::End;
    return result.end == End::Eos ? 0 : result.end == End::Refused ? 3 : 1;
}
