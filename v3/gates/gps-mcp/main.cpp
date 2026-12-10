// main.cpp – gps-mcp: the studio for an AI client, over the Model Context Protocol (docs/v3/step6-studio-mcp.md §4.5).
//   gps-mcp [--headless] [--audit-dir <folder>]
// One JSON-RPC message a line on stdin and stdout; logs on stderr. It ends when stdin does, after everything asked was
// answered; SIGINT and SIGTERM end it at once. Exit: 0, 2 usage.
// A gate: it reads arguments and wires the modules; it holds no rule.
#include <cstdio>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "ai/audit/audit.h"
#include "ai/tools/tools.h"
#include "ai/transport/transport.h"
#include "doc/session/session.h"
#include "engine/supervisor/supervisor.h"
#include "forge/store/store.h"
#include "gst/base/init.h"
#include "os/cli/cli.h"
#include "os/places/places.h"

namespace {

using namespace gps;

const char* const kUsage =
    "Usage: gps-mcp [OPTIONS]\n\n"
    "Serves AI clients over the Model Context Protocol, on stdin and stdout.\n"
    "  --audit-dir <folder>   Where mcp_audit.jsonl is kept\n"
    "  --headless             Nothing: it is so always\n"
    "  -h, --help             This text\n";
// How long stopping may take: a build, the engine's workers; then nothing is left running behind.
constexpr long kForceEndMs = 10'000;

struct Options {
    bool help = false;
    std::string auditFolder;
};

std::optional<Options> optionsIn(const std::vector<std::string>& arguments) {
    Options o;
    for (size_t i = 0; i < arguments.size(); ++i) {
        const std::string& a = arguments[i];
        if (a == "--help" || a == "-h") o.help = true;
        else if (a == "--audit-dir" && i + 1 < arguments.size()) o.auditFolder = arguments[++i];
        else if (a.rfind("--audit-dir=", 0) == 0) o.auditFolder = a.substr(a.find('=') + 1);
        else if (a != "--headless") return std::nullopt;
    }
    return o;
}

int serve(const std::string& auditFolder) {
    os::JsonOut out;
    std::string why;
    if (!gst::init(nullptr, nullptr, &why)) {  // doc.templates reads caps with it
        std::fprintf(stderr, "GStreamer cannot start: %s\n", why.c_str());
        return 2;
    }
    os::catchStopSignals(kForceEndMs);

    const os::Places places = os::places();
    std::vector<std::string> libraries = places.templatePath;
    libraries.push_back(places.templates);
    engine::SupervisorEngine engine({places.worker, {forge::binaries(places.plugins)}});
    doc::Session session(engine, libraries);
    ai::AuditLog log(auditFolder.empty() ? places.mcpAudit : auditFolder);
    ai::Server server({session, engine}, log, GPS_VERSION);
    ai::serve(0, [&](const std::string& line) { out.line(line); },
              [&](const ai::Request& request, const std::function<bool()>& stop) { return server.answer(request, stop); }, os::stopRequested);
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    const auto options = optionsIn(std::vector<std::string>(argv + 1, argv + argc));
    if (!options) {
        std::fprintf(stderr, "%s", kUsage);
        return 2;
    }
    if (options->help) {
        std::printf("%s", kUsage);
        return 0;
    }
    return serve(options->auditFolder);
}
