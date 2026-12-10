// main.cpp – gps-element: makes and changes custom GStreamer elements (docs/v3/step4-element-workshop.md §5).
//   gps-element --plugins <folder> new <definition.json> | update <id> <definition.json> | list
// One JSON line on stdout; logs on stderr. Exit: 0 done, 1 not done, 2 usage.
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
#include "wire/wire.h"

namespace {

using namespace gps;

const char* const kUsage = "gps-element --plugins <folder> new <definition.json> | update <id> <definition.json> | list";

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
    return {0, wire::toJson(wire::ElementReply{"ok", "", entry.spec.id, entry.folder, entry.source})};
}

std::variant<forge::Spec, std::string> definition(const std::string& path) {
    const auto text = os::readFile(path);
    if (!text) return "cannot read " + path;
    return forge::specOf(*text);
}

Reply listed(const forge::Workshop& workshop) {
    wire::ElementList list;
    for (const forge::Entry& e : workshop.list()) list.plugins.push_back({e.spec.id, e.spec.longName, e.binaryOnly, e.folder, e.source});
    return {0, wire::toJson(list)};
}

Reply answer(forge::Workshop& workshop, const Words& words) {
    const std::string command = words.empty() ? "" : words[0];
    if (command == "list" && words.size() == 1) return listed(workshop);
    const bool create = command == "new" && words.size() == 2;
    if (!create && !(command == "update" && words.size() == 3)) return usage();
    const auto spec = definition(words.back());
    if (auto* why = std::get_if<std::string>(&spec)) return failed(*why);
    return done(create ? workshop.create(std::get<forge::Spec>(spec)) : workshop.update(words[1], std::get<forge::Spec>(spec)));
}

Reply answer(const Words& arguments) {
    Words words;
    std::string root;
    for (size_t i = 0; i < arguments.size(); ++i) {
        if (arguments[i] == "--plugins" && i + 1 < arguments.size()) root = arguments[++i];
        else if (arguments[i].rfind("--", 0) == 0) return usage();
        else words.push_back(arguments[i]);
    }
    if (root.empty()) return usage();
    root = os::absolutePath(root);  // it goes into GStreamer's plugin path, which a relative one would spoil
    engine::SupervisorEngine engine({os::programFolder() + "/gps-engine-worker", {forge::binaries(root)}});
    forge::Workshop workshop(engine, root);
    return answer(workshop, words);
}

}  // namespace

int main(int argc, char** argv) {
    os::JsonOut out;
    const Reply reply = answer(Words(argv + 1, argv + argc));
    out.line(reply.json);
    return reply.exit;
}
