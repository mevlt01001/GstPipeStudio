// main.cpp – gps-ship: makes a .conf into a shared library for other programs (docs/v3/step5-packager.md §5).
//   gps-ship <pipeline.conf> <name> <folder> [--version <text>] [--description <text>] [--plugins <folder>]
// --plugins: the custom elements' folder (gps-element's); those the pipeline uses go into the package.
// One JSON line on stdout; the compiler's output and logs on stderr. Exit: 0 done, 1 not done, 2 usage.
// SIGINT and SIGTERM stop it; the folder is then as it was.
// A gate: it reads arguments, wires the modules and turns their answer into an exit code; it holds no rule.
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <variant>
#include <vector>

#include "doc/planning/planning.h"
#include "engine/supervisor/supervisor.h"
#include "forge/store/store.h"
#include "gst/base/init.h"
#include "os/cli/cli.h"
#include "os/files/files.h"
#include "ship/package/package.h"
#include "wire/wire.h"

namespace {

using namespace gps;

const char* const kUsage = "gps-ship <pipeline.conf> <name> <folder> [--version <text>] [--description <text>] [--plugins <folder>]";
// How long stopping may take: the compiler 2 s, then the line on stdout.
constexpr long kForceEndMs = 5000;

struct Reply {
    int exit = 0;
    std::string json;
};

Reply usage() {
    std::fprintf(stderr, "%s\n", kUsage);
    return {2, wire::toJson(wire::ErrorReply{kUsage})};
}

// The process's own settings: read here, passed down.
std::string environment(const char* name) {
    const char* value = std::getenv(name);
    return value ? value : "";
}

Reply replyTo(const ship::Outcome& outcome) {
    wire::ShipReply reply;
    reply.status = outcome.package ? "ok" : "error";
    reply.message = outcome.message;
    for (const os::Diagnostic& d : outcome.diagnostics) reply.diagnostics.push_back({d.file, d.line, d.column, d.severity, d.message});
    if (outcome.package) {
        const ship::Manifest& m = outcome.package->manifest;
        reply.name = m.name;
        reply.library = outcome.package->library;
        reply.guide = outcome.package->guide;
        reply.example = outcome.package->example;
        for (const ship::Param& p : m.params) reply.params.push_back({p.name, p.element, p.property, nameOf(p.type), p.defaultValue});
        for (const ship::Port& p : m.ports) reply.ports.push_back({p.name, p.element, p.pad, p.caps, p.isSrc});
    }
    return {outcome.package ? 0 : 1, wire::toJson(reply)};
}

Reply answer(const std::vector<std::string>& arguments) {
    std::vector<std::string> words;
    std::map<std::string, std::string> options{{"--version", ""}, {"--description", ""}, {"--plugins", ""}};
    for (size_t i = 0; i < arguments.size(); ++i) {
        if (options.count(arguments[i]) && i + 1 < arguments.size()) {
            const std::string& option = arguments[i++];
            options[option] = arguments[i];
        } else if (arguments[i].rfind("--", 0) == 0) return usage();
        else words.push_back(arguments[i]);
    }
    if (words.size() != 3) return usage();

    auto planned = doc::planOfFile(words[0], os::pathList(environment("GPS_TEMPLATE_PATH")));
    if (auto* why = std::get_if<std::string>(&planned)) return replyTo({std::nullopt, words[0] + ": " + *why, {}});
    ship::Order order{words[1], options["--version"], options["--description"], std::move(std::get<model::Plan>(planned)), {}};

    engine::SupervisorOptions engineOptions{os::programFolder() + "/gps-engine-worker"};
    if (!options["--plugins"].empty()) {
        const std::string root = os::absolutePath(options["--plugins"]);
        engineOptions.pluginDirs = {forge::binaries(root)};
        for (const forge::Entry& e : forge::Store(root).list()) {
            if (e.installed != forge::Installed::No) order.modules[e.spec.id] = forge::binaries(root) + "/" + e.module;
        }
    }
    const std::string kit = environment("GPS_PACKAGE_KIT_DIR");
    const ship::Places places{kit.empty() ? os::programFolder() + "/../kit" : os::absolutePath(kit),
                              os::absolutePath(words[2])};
    os::catchStopSignals(kForceEndMs);
    engine::SupervisorEngine engine(engineOptions);
    return replyTo(ship::package(engine, order, places, [](const std::string& line) { std::fprintf(stderr, "%s\n", line.c_str()); }, os::stopRequested));
}

}  // namespace

int main(int argc, char** argv) {
    os::JsonOut out;
    std::string why;
    if (!gst::init(&argc, &argv, &why)) {  // doc.templates reads caps with it
        std::fprintf(stderr, "GStreamer cannot start: %s\n", why.c_str());
        return 2;
    }
    const Reply reply = answer(std::vector<std::string>(argv + 1, argv + argc));
    out.line(reply.json);
    return reply.exit;
}
