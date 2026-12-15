// main.cc – gps-inspect: the registry's answers with v2's contract
// (tests/cli/cli_inspect_test.py is its acceptance test).
//   gps-inspect version | list | element <factory> | plugin-file <module> |
//   compatible [--caps <caps>] | caps <caps>
// One JSON line on stdout. Exit 0 for every answer, errors included; 1 when
// `version` finds GStreamer unable to start; 2 for usage. plugin-file loads the
// module into this process (the GUI's isolation is engine.supervisor's). A
// gate: it reads arguments, asks the engine and prints its answer; it holds no
// rule.
// SPDX-License-Identifier: MIT
#include <algorithm>
#include <cstdio>
#include <iterator>
#include <string>
#include <variant>
#include <vector>

#include "engine/local/local.h"
#include "gst/base/init.h"
#include "os/cli/cli.h"
#include "wire/wire.h"

namespace {

using namespace gps;
using Arguments = std::vector<std::string>;

// An answer, or the error reply when the engine says why not.
template <class T, class Wrap>
std::string answer(const std::variant<T, std::string>& r, Wrap wrap) {
  if (auto* why = std::get_if<std::string>(&r))
    return wire::toJson(wire::ErrorReply{*why});
  return wire::toJson(wrap(std::get<T>(r)));
}

struct Command {
  const char* name;
  const char* usageSuffix;
  bool (*accepts)(const Arguments&);
  std::string (*reply)(engine::Catalog&, const Arguments&);
};

bool noOperands(const Arguments& args) { return args.size() == 1; }
bool oneOperand(const Arguments& args) { return args.size() == 2; }
auto same = [](const auto& v) { return v; };

const Command kCommands[]{
    {"version", "", noOperands,
     [](engine::Catalog& c, const Arguments&) {
       return wire::toJson(c.version());
     }},
    {"list", "", noOperands,
     [](engine::Catalog& c, const Arguments&) {
       return wire::toJson(wire::FactoryList{c.factories()});
     }},
    {"element", " <factory>", oneOperand,
     [](engine::Catalog& c, const Arguments& a) {
       return answer(c.factory(a[1]), same);
     }},
    {"plugin-file", " <module>", oneOperand,
     [](engine::Catalog& c, const Arguments& a) {
       return answer(c.pluginFile(a[1]),
                     [](const auto& list) { return wire::FactoryList{list}; });
     }},
    {"compatible", " [--caps <caps>]",
     [](const Arguments& a) {
       return noOperands(a) || (a.size() == 3 && a[1] == "--caps");
     },
     [](engine::Catalog& c, const Arguments& a) {
       return answer(
           c.compatible(noOperands(a) ? "" : a[2]),
           [](const auto& names) { return wire::CompatibleFactories{names}; });
     }},
    {"caps", " <caps>", oneOperand,
     [](engine::Catalog& c, const Arguments& a) {
       return wire::toJson(c.caps(a[1]));
     }},
};

std::string usage() {
  std::string text = "gps-inspect";
  const char* separator = " ";
  for (const Command& c : kCommands) {
    text.append(separator).append(c.name).append(c.usageSuffix);
    separator = " | ";
  }
  return text;
}

int usageError(os::JsonOut& out, const std::string& message) {
  std::fprintf(stderr, "%s\n", message.c_str());
  out.line(wire::toJson(wire::ErrorReply{message}));
  return 2;
}

}  // namespace

int main(int argc, char** argv) {
  os::JsonOut out;
  const bool asksVersion = argc == 2 && std::string(argv[1]) == "version";
  std::string why;
  if (!gst::init(&argc, &argv, &why)) {
    std::fprintf(stderr, "GStreamer cannot start: %s\n", why.c_str());
    if (!asksVersion) return 2;
    out.line(
        wire::toJson(wire::ErrorReply{"GStreamer cannot start: " + why +
                                      ". Check that GStreamer is installed."}));
    return 1;
  }
  const Arguments args(argv + 1, argv + argc);
  if (args.empty()) return usageError(out, usage());
  const auto command =
      std::find_if(std::begin(kCommands), std::end(kCommands),
                   [&](const Command& c) { return args.front() == c.name; });
  if (command == std::end(kCommands) || !command->accepts(args))
    return usageError(out,
                      "unknown command or missing argument: " + args.front());
  engine::LocalEngine engine;
  out.line(command->reply(engine, args));
  return 0;
}
