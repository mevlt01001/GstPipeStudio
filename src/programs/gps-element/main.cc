// main.cc – gps-element: makes and changes custom GStreamer elements.
//   gps-element [--plugins <folder>] <command> …
//     new <id> --kind <kind> | new <definition.json>
//     update <id> <definition.json> | list
//     build <id> | install <id> | import <folder or .so> | remove <id>
//     parts <id> | check <id> | set-hole <id> <hole> <file> | restore <id>
//     script <id> | set-script <id> <file> | analyze <id>
//     blocks <id> | set-blocks <id> <file> | way <id>
//     try <id> [<folder>]
// parts: the C++ file as its frozen parts and holes; check: exit 1 when a
// frozen part was changed by hand; restore puts the frozen parts back.
// script: the work hole in the element language (forge.script), and its
// problems; set-script writes the hole from a script, or says why not.
// analyze: the compiler checks the C++ without building it; each diagnostic
// names its part and, under a script, the script's line.
// blocks: the work as blocks and the palette; set-blocks writes the work from
// blocks (they are a script). way: what happens to a buffer in the element,
// step by step. try: the installed element played on a moving test picture, and
// what it did to it; with a folder, the pictures before and after are written
// there.
// --plugins: the custom elements' folder; otherwise the user's own (os.places).
// One JSON line on stdout; the compiler's output and logs on stderr. Exit: 0
// done, 1 not done, 2 usage. SIGINT and SIGTERM stop a build. It reads
// arguments, wires the modules and turns their answer into an exit code; it
// holds no rule.
// SPDX-License-Identifier: MIT
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "engine/supervisor/supervisor.h"
#include "forge/spec/spec.h"
#include "forge/store/store.h"
#include "forge/trial/trial.h"
#include "forge/workshop/workshop.h"
#include "gst/base/init.h"
#include "os/cli/cli.h"
#include "os/files/files.h"
#include "os/places/places.h"
#include "wire/wire.h"

namespace {

namespace engine = gps::engine;
namespace forge = gps::forge;
namespace os = gps::os;
namespace wire = gps::wire;

const char* const kHelp =
    R"(Usage: gps-element [--plugins <folder>] <command> ...

Makes GStreamer elements of your own.

The element
  new <id> --kind <kind>         Begins one; <id> is its name in a pipeline
  list
  build <id>                     Compiles it
  install <id>                   Pipelines can use it from now on
  try <id> [<folder>]            Plays it on a moving test picture; the pictures
                                 before and after go to the folder
  import <folder | file.so>      One that was made elsewhere
  remove <id>                    To the trash

What it does, in one of three ways; each writes the same C++ file
  script <id>                    In the studio's small language
  set-script <id> <file>
  blocks <id>                    As blocks, with those there are to choose from
  set-blocks <id> <file>
  parts <id>                     As C++, the parts that are yours marked
  set-hole <id> <part> <file>    Writes one of yours

To look at
  way <id>                       What happens to a buffer in it, step by step
  analyze <id>                   The compiler's findings, without building
  check <id>                     Whether a part that is not yours was changed
  restore <id>                   Puts those parts back

The kinds
  video-filter      Gets a picture and gives it on, changed
  audio-filter      Gets sound and gives it on, changed
  transform         Gets data of any kind and gives it on, or drops it
  source            Fills empty pictures
  sink              Gets pictures and gives nothing on
  general-element   Any number of inputs and outputs, written in C++

Its pads and properties
  new <definition.json>          Begins one with these
  update <id> <definition.json>  Changes them; what you wrote stays
  They stand in plugin.json, in the element's folder: copy it and change it.

--plugins <folder>   Where the elements are; otherwise your own folder

The answer is one line of JSON on stdout; what happens meanwhile is on stderr.
Exit: 0 done, 1 not done, 2 wrong arguments.
)";

const char* const kUsage =
    "gps-element [--plugins <folder>] new <id> --kind <kind> | new "
    "<definition.json> | update <id> <definition.json> | list"
    " | build <id> | install <id> | import <folder or .so> | remove <id>"
    " | parts <id> | check <id> | set-hole <id> <hole> <file> | restore <id>"
    " | script <id> | set-script <id> <file> | analyze <id>"
    " | blocks <id> | set-blocks <id> <file> | way <id>"
    " | try <id> [<folder>]";
// How long a stopped build may take to end: the compiler 2 s, then the line on
// stdout.
constexpr std::int64_t kForceEndMs = 5000;

using Words = std::vector<std::string>;
struct Reply {
  int exit = 0;
  std::string json;
};

Reply Usage() {
  std::fprintf(stderr, "%s\n", kUsage);
  return {2, wire::ToJson(wire::ErrorReply{kUsage})};
}

Reply Said(const wire::ElementReply& reply) {
  return {reply.status == "ok" ? 0 : 1, wire::ToJson(reply)};
}

Reply Built(forge::Workshop& workshop, const std::string& id) {
  os::CatchStopSignals(kForceEndMs);
  return Said(forge::ReplyTo(workshop.Build(
                                 id,
                                 [](const std::string& line) {
                                   std::fprintf(stderr, "%s\n", line.c_str());
                                 },
                                 os::StopRequested),
                             id));
}

Reply Imported(forge::Workshop& workshop, const std::string& given) {
  const std::string path = os::AbsolutePath(given);
  return Said(os::IsFolder(path)
                  ? forge::ReplyTo(workshop.ImportFolder(path))
                  : forge::ReplyTo(workshop.ImportModule(path), ""));
}

Reply Begun(forge::Workshop& workshop, const std::string& id,
            const std::string& word) {
  if (const auto kind = forge::KindOf(word)) {
    return Said(forge::ReplyTo(workshop.Begin(id, id, *kind)));
  }
  std::string kinds;
  for (const std::string& k : forge::Kinds()) {
    kinds += (kinds.empty() ? "" : ", ") + k;
  }
  const std::string why =
      "There is no kind " + word + ". The kinds are: " + kinds + ".";
  std::fprintf(stderr, "%s\n", why.c_str());
  return {2, wire::ToJson(wire::ErrorReply{why})};
}

std::variant<forge::Spec, std::string> Definition(const std::string& path) {
  const auto text = os::ReadFile(path);
  if (!text) return "cannot read " + path;
  return forge::SpecOf(*text);
}

Reply Tried(gps::engine::Runner& engine, const forge::Workshop& workshop,
            const std::string& id, const std::string& folder) {
  for (const forge::Entry& e : workshop.List()) {
    if (e.spec.id != id) continue;
    os::CatchStopSignals(kForceEndMs);
    const forge::Trial trial = forge::Try(engine, e, os::StopRequested);
    for (const std::string& line : trial.lines) {
      std::fprintf(stderr, "%s\n", line.c_str());
    }
    return {trial.why.empty() ? 0 : 1,
            wire::ToJson(forge::ReplyTo(trial, id, folder))};
  }
  return Said(forge::Failure("There is no plugin " + id + "."));
}

Reply answer(gps::engine::Runner& engine, forge::Workshop& workshop,
             const Words& words) {
  const std::string command = words.empty() ? "" : words[0];
  if (command == "list" && words.size() == 1) {
    return {0, wire::ToJson(forge::ListOf(workshop.List()))};
  }
  if (command == "build" && words.size() == 2) return Built(workshop, words[1]);
  if ((command == "parts" || command == "check") && words.size() == 2) {
    const wire::ElementParts parts = workshop.PartsOf(words[1]);
    bool errors = false;
    for (const wire::ScriptProblem& p : parts.problems) {
      errors = errors || p.severity == "error";
    }
    const bool fine =
        parts.status == "ok" &&
        (command == "parts" || (parts.changed.empty() && !errors));
    return {fine ? 0 : 1, wire::ToJson(parts)};
  }
  if (command == "set-hole" && words.size() == 4) {
    const auto text = os::ReadFile(words[3]);
    if (!text) return Said(forge::Failure("cannot read " + words[3]));
    return Said(forge::ReplyTo(workshop.SetHole(words[1], words[2], *text)));
  }
  if (command == "analyze" && words.size() == 2) {
    const wire::ElementReply reply =
        workshop.Analyze(words[1], std::nullopt, {});
    return {reply.status == "ok" ? 0 : 1, wire::ToJson(reply)};
  }
  if (command == "script" && words.size() == 2) {
    const wire::ElementScript script = workshop.Script(words[1]);
    return {script.status == "ok" ? 0 : 1, wire::ToJson(script)};
  }
  if (command == "set-script" && words.size() == 3) {
    const auto text = os::ReadFile(words[2]);
    if (!text) return Said(forge::Failure("cannot read " + words[2]));
    const wire::ElementScript script = workshop.SetScript(words[1], *text);
    return {script.status == "ok" ? 0 : 1, wire::ToJson(script)};
  }
  if (command == "blocks" && words.size() == 2) {
    const wire::ElementBlocks blocks = workshop.Blocks(words[1]);
    return {blocks.status == "ok" ? 0 : 1, wire::ToJson(blocks)};
  }
  if (command == "way" && words.size() == 2) {
    const wire::ElementWay way = workshop.Way(words[1]);
    return {way.status == "ok" ? 0 : 1, wire::ToJson(way)};
  }
  if (command == "try" && (words.size() == 2 || words.size() == 3)) {
    return Tried(engine, workshop, words[1],
                 words.size() == 3 ? os::AbsolutePath(words[2]) : "");
  }
  if (command == "set-blocks" && words.size() == 3) {
    const auto text = os::ReadFile(words[2]);
    if (!text) return Said(forge::Failure("cannot read " + words[2]));
    const wire::ElementBlocks blocks = workshop.SetBlocks(words[1], *text);
    return {blocks.status == "ok" ? 0 : 1, wire::ToJson(blocks)};
  }
  if (command == "restore" && words.size() == 2) {
    return Said(forge::ReplyTo(workshop.Restore(words[1])));
  }
  if (command == "install" && words.size() == 2) {
    return Said(forge::ReplyTo(workshop.Install(words[1]), words[1]));
  }
  if (command == "import" && words.size() == 2) {
    return Imported(workshop, words[1]);
  }
  if (command == "remove" && words.size() == 2) {
    if (auto why = workshop.Remove(words[1], os::places().trash)) {
      return Said(forge::Failure(*why));
    }
    return {0, wire::ToJson(forge::ListOf(workshop.List()))};
  }
  const bool create = command == "new" && words.size() == 2;
  if (!create && !(command == "update" && words.size() == 3)) return Usage();
  if (create && !os::ReadFile(words[1])) {
    return Said(forge::Failure("cannot read " + words[1] +
                               ". Without a definition a new element begins "
                               "with: gps-element new <id> --kind <kind>"));
  }
  const auto spec = Definition(words.back());
  if (auto* why = std::get_if<std::string>(&spec)) {
    return Said(forge::Failure(*why));
  }
  return Said(forge::ReplyTo(
      create ? workshop.Create(std::get<forge::Spec>(spec))
             : workshop.Update(words[1], std::get<forge::Spec>(spec))));
}

Reply answer(const Words& arguments) {
  Words words;
  const os::Places places = os::places();
  std::string root = places.plugins, kind;
  for (size_t i = 0; i < arguments.size(); ++i) {
    if (arguments[i] == "--plugins" && i + 1 < arguments.size()) {
      root = arguments[++i];
    } else if (arguments[i] == "--kind" && i + 1 < arguments.size()) {
      kind = arguments[++i];
    } else if (arguments[i].rfind("--", 0) == 0) {
      return Usage();
    } else {
      words.push_back(arguments[i]);
    }
  }
  const bool begins = words.size() == 2 && words[0] == "new" && !kind.empty();
  if (root.empty() || (!kind.empty() && !begins)) return Usage();
  root = os::AbsolutePath(root);  // it goes into GStreamer's plugin path, which
                                  // a relative one would spoil
  engine::SupervisorEngine engine({places.worker, {forge::Binaries(root)}});
  forge::Workshop workshop(engine, {root, places.element_sdk});
  return begins ? Begun(workshop, words[1], kind)
                : answer(engine, workshop, words);
}

}  // namespace

int main(int argc, char** argv) {
  if (os::Answered(argc, argv, kHelp, gps::gst::LibraryVersion())) return 0;
  os::JsonOut out;
  const Reply reply = answer(Words(argv + 1, argv + argc));
  out.Line(reply.json);
  return reply.exit;
}
