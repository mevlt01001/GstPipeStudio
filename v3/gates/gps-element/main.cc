// main.cc – gps-element: makes and changes custom GStreamer elements
// (docs/v3/step4-element-workshop.md §5).
//   gps-element [--plugins <folder>] new <definition.json> | update <id>
//   <definition.json> | list
//                                | build <id> | install <id> | import <folder
//                                or .so>
// --plugins: the custom elements' folder; otherwise the user's own (os.places).
// One JSON line on stdout; the compiler's output and logs on stderr. Exit: 0
// done, 1 not done, 2 usage. SIGINT and SIGTERM stop a build. A gate: it reads
// arguments, wires the modules and turns their answer into an exit code; it
// holds no rule.
// SPDX-License-Identifier: MIT
#include <cstdint>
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
#include "wire/wire.h"

namespace {

namespace engine = gps::engine;
namespace forge = gps::forge;
namespace os = gps::os;
namespace wire = gps::wire;

const char* const kUsage =
    "gps-element [--plugins <folder>] new <definition.json> | update <id> "
    "<definition.json> | list"
    " | build <id> | install <id> | import <folder or .so>";
// How long a stopped build may take to end: the compiler 2 s, then the line on
// stdout.
constexpr std::int64_t kForceEndMs = 5000;

using Words = std::vector<std::string>;
struct Reply {
  int exit = 0;
  std::string json;
};

Reply usage() {
  std::fprintf(stderr, "%s\n", kUsage);
  return {2, wire::ToJson(wire::ErrorReply{kUsage})};
}

Reply said(const wire::ElementReply& reply) {
  return {reply.status == "ok" ? 0 : 1, wire::ToJson(reply)};
}

Reply built(forge::Workshop& workshop, const std::string& id) {
  os::CatchStopSignals(kForceEndMs);
  return said(forge::ReplyTo(workshop.build(
                                 id,
                                 [](const std::string& line) {
                                   std::fprintf(stderr, "%s\n", line.c_str());
                                 },
                                 os::StopRequested),
                             id));
}

Reply imported(forge::Workshop& workshop, const std::string& given) {
  const std::string path = os::AbsolutePath(given);
  return said(os::IsFolder(path)
                  ? forge::ReplyTo(workshop.ImportFolder(path))
                  : forge::ReplyTo(workshop.ImportModule(path), ""));
}

std::variant<forge::Spec, std::string> definition(const std::string& path) {
  const auto text = os::ReadFile(path);
  if (!text) return "cannot read " + path;
  return forge::SpecOf(*text);
}

Reply answer(forge::Workshop& workshop, const Words& words) {
  const std::string command = words.empty() ? "" : words[0];
  if (command == "list" && words.size() == 1) {
    return {0, wire::ToJson(forge::ListOf(workshop.list()))};
  }
  if (command == "build" && words.size() == 2) return built(workshop, words[1]);
  if (command == "install" && words.size() == 2) {
    return said(forge::ReplyTo(workshop.install(words[1]), words[1]));
  }
  if (command == "import" && words.size() == 2) {
    return imported(workshop, words[1]);
  }
  const bool create = command == "new" && words.size() == 2;
  if (!create && !(command == "update" && words.size() == 3)) return usage();
  const auto spec = definition(words.back());
  if (auto* why = std::get_if<std::string>(&spec)) {
    return said(forge::failure(*why));
  }
  return said(forge::ReplyTo(
      create ? workshop.create(std::get<forge::Spec>(spec))
             : workshop.update(words[1], std::get<forge::Spec>(spec))));
}

Reply answer(const Words& arguments) {
  Words words;
  const os::Places places = os::places();
  std::string root = places.plugins;
  for (size_t i = 0; i < arguments.size(); ++i) {
    if (arguments[i] == "--plugins" && i + 1 < arguments.size()) {
      root = arguments[++i];
    } else if (arguments[i].rfind("--", 0) == 0) {
      return usage();
    } else {
      words.push_back(arguments[i]);
    }
  }
  if (root.empty()) return usage();
  root = os::AbsolutePath(root);  // it goes into GStreamer's plugin path, which
                                  // a relative one would spoil
  engine::SupervisorEngine engine({places.worker, {forge::binaries(root)}});
  forge::Workshop workshop(engine, {root, places.element_sdk});
  return answer(workshop, words);
}

}  // namespace

int main(int argc, char** argv) {
  os::JsonOut out;
  const Reply reply = answer(Words(argv + 1, argv + argc));
  out.line(reply.json);
  return reply.exit;
}
