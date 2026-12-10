// main.cpp – gps-element: makes and changes custom GStreamer elements (docs/v3/step4-element-workshop.md §5).
//   gps-element [--plugins <folder>] new <definition.json> | update <id> <definition.json> | list
//                                | build <id> | install <id> | import <folder or .so>
// --plugins: the custom elements' folder; otherwise the user's own (os.places).
// One JSON line on stdout; the compiler's output and logs on stderr. Exit: 0 done, 1 not done, 2 usage.
// SIGINT and SIGTERM stop a build.
// A gate: it reads arguments, wires the modules and turns their answer into an exit code; it holds no rule.
#include <cstdio>
#include <string>
#include <variant>
#include <vector>

#include "engine/supervisor/supervisor.h"
#include "forge/spec/spec.h"
#include "forge/store/store.h"
#include "forge/workshop/workshop.h"
#include "os/cli/cli.h"
#include "os/files/files.h"
#include "os/places/places.h"
#include "os/toolchain/toolchain.h"
#include "wire/wire.h"

namespace {

using namespace gps;

const char* const kUsage = "gps-element [--plugins <folder>] new <definition.json> | update <id> <definition.json> | list"
    " | build <id> | install <id> | import <folder or .so>";
// How long a stopped build may take to end: the compiler 2 s, then the line on stdout.
constexpr long kForceEndMs = 5000;

using Words = std::vector<std::string>;
struct Reply {
    int exit = 0;
    std::string json;
};

Reply usage() {
    std::fprintf(stderr, "%s\n", kUsage);
    return {2, wire::toJson(wire::ErrorReply{kUsage})};
}

Reply failed(const std::string& why) {
    wire::ElementReply reply;
    reply.status = "error";
    reply.message = why;
    return {1, wire::toJson(reply)};
}

Reply done(const std::variant<forge::Entry, std::string>& answer) {
    if (auto* why = std::get_if<std::string>(&answer)) return failed(*why);
    const auto& entry = std::get<forge::Entry>(answer);
    wire::ElementReply reply;
    reply.status = "ok";
    reply.id = entry.spec.id;
    reply.folder = entry.folder;
    reply.source = entry.source;
    return {0, wire::toJson(reply)};
}

Reply done(const std::variant<forge::Installation, std::string>& answer, const std::string& id) {
    if (auto* why = std::get_if<std::string>(&answer)) return failed(*why);
    wire::ElementReply reply;
    reply.status = "ok";
    reply.id = id;
    reply.module = std::get<forge::Installation>(answer).module;
    reply.factories = std::get<forge::Installation>(answer).factories;
    return {0, wire::toJson(reply)};
}

Reply built(forge::Workshop& workshop, const std::string& id) {
    os::catchStopSignals(kForceEndMs);
    const auto report = workshop.build(id, [](const std::string& line) { std::fprintf(stderr, "%s\n", line.c_str()); }, os::stopRequested);
    wire::ElementReply reply;
    reply.status = report.ok ? "ok" : "error";
    reply.message = report.message;
    reply.id = id;
    reply.module = report.module;
    for (const os::Diagnostic& d : report.diagnostics) reply.diagnostics.push_back({d.file, d.line, d.column, d.severity, d.message});
    return {report.ok ? 0 : 1, wire::toJson(reply)};
}

Reply imported(forge::Workshop& workshop, const std::string& given) {
    const std::string path = os::absolutePath(given);
    return os::isFolder(path) ? done(workshop.importFolder(path)) : done(workshop.importModule(path), "");
}

std::variant<forge::Spec, std::string> definition(const std::string& path) {
    const auto text = os::readFile(path);
    if (!text) return "cannot read " + path;
    return forge::specOf(*text);
}

Reply listed(const forge::Workshop& workshop) {
    wire::ElementList list;
    for (const forge::Entry& e : workshop.list())
        list.plugins.push_back({e.spec.id, e.spec.longName, name(e.state), name(e.installed), e.binaryOnly, e.folder, e.source, e.error});
    return {0, wire::toJson(list)};
}

Reply answer(forge::Workshop& workshop, const Words& words) {
    const std::string command = words.empty() ? "" : words[0];
    if (command == "list" && words.size() == 1) return listed(workshop);
    if (command == "build" && words.size() == 2) return built(workshop, words[1]);
    if (command == "install" && words.size() == 2) return done(workshop.install(words[1]), words[1]);
    if (command == "import" && words.size() == 2) return imported(workshop, words[1]);
    const bool create = command == "new" && words.size() == 2;
    if (!create && !(command == "update" && words.size() == 3)) return usage();
    const auto spec = definition(words.back());
    if (auto* why = std::get_if<std::string>(&spec)) return failed(*why);
    return done(create ? workshop.create(std::get<forge::Spec>(spec)) : workshop.update(words[1], std::get<forge::Spec>(spec)));
}

Reply answer(const Words& arguments) {
    Words words;
    const os::Places places = os::places();
    std::string root = places.plugins;
    for (size_t i = 0; i < arguments.size(); ++i) {
        if (arguments[i] == "--plugins" && i + 1 < arguments.size()) root = arguments[++i];
        else if (arguments[i].rfind("--", 0) == 0) return usage();
        else words.push_back(arguments[i]);
    }
    if (root.empty()) return usage();
    root = os::absolutePath(root);  // it goes into GStreamer's plugin path, which a relative one would spoil
    engine::SupervisorEngine engine({places.worker, {forge::binaries(root)}});
    forge::Workshop workshop(engine, {root, places.elementSdk});
    return answer(workshop, words);
}

}  // namespace

int main(int argc, char** argv) {
    os::JsonOut out;
    const Reply reply = answer(Words(argv + 1, argv + argc));
    out.line(reply.json);
    return reply.exit;
}
