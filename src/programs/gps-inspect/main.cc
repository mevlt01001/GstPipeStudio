// main.cc – gps-inspect: what the installed elements are and what fits them.
//   gps-inspect version | list [--everyday] [--text <words>] [--role <r>]
//   [--pads <p>] [--domain <d>] | element <factory> | plugin-file <module> |
//   compatible [--caps <caps>] | caps <caps>
// One JSON line on stdout. Exit 0 for every answer, errors included; 1 when
// `version` finds GStreamer unable to start; 2 for usage. plugin-file loads the
// module into this process (the GUI's isolation is engine.supervisor's). It
// reads arguments, asks the engine and prints its answer; it holds no rule.
// SPDX-License-Identifier: MIT
#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <iterator>
#include <optional>
#include <set>
#include <string>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "engine/local/local.h"
#include "forge/store/store.h"
#include "gst/base/init.h"
#include "gst/registry/registry.h"
#include "model/catalog/catalog.h"
#include "model/everyday/everyday.h"
#include "model/factoryfilter/factoryfilter.h"
#include "os/cli/cli.h"
#include "os/places/places.h"
#include "wire/wire.h"

namespace {

namespace engine = gps::engine;
namespace forge = gps::forge;
namespace gst = gps::gst;
namespace model = gps::model;
namespace os = gps::os;
namespace wire = gps::wire;
using Arguments = std::vector<std::string>;

// An answer, or the error reply when the engine says why not.
template <class T, class Wrap>
std::string answer(const std::variant<T, std::string>& r, Wrap wrap) {
  if (auto* why = std::get_if<std::string>(&r)) {
    return wire::ToJson(wire::ErrorReply{*why});
  }
  return wire::ToJson(wrap(std::get<T>(r)));
}

struct Command {
  const char* name;
  const char* usage_suffix;
  bool (*accepts)(const Arguments&);
  std::string (*reply)(engine::Catalog&, const Arguments&);
};

bool NoOperands(const Arguments& args) { return args.size() == 1; }
bool OneOperand(const Arguments& args) { return args.size() == 2; }

struct ListOptions {
  model::FactoryFilter filter;
  bool everyday = false;
};

// list's options, each at most once; nothing when one is wrong.
std::optional<ListOptions> OptionsOf(const Arguments& args) {
  ListOptions options;
  model::FactoryFilter& filter = options.filter;
  std::set<std::string> seen;
  for (std::size_t i = 1; i < args.size(); i += 2) {
    if (!seen.insert(args[i]).second) return std::nullopt;
    if (args[i] == "--everyday") {
      options.everyday = true;
      --i;  // it has no value
      continue;
    }
    if (i + 1 >= args.size()) return std::nullopt;
    const std::string& value = args[i + 1];
    if (args[i] == "--text") {
      filter.text = value;
    } else if (args[i] == "--role" && model::RoleNamed(value)) {
      filter.role = *model::RoleNamed(value);
    } else if (args[i] == "--pads" && model::PadsNamed(value)) {
      filter.pads = *model::PadsNamed(value);
    } else if (args[i] == "--domain" && model::DomainNamed(value)) {
      filter.domain = *model::DomainNamed(value);
    } else {
      return std::nullopt;
    }
  }
  return options;
}

std::string List(engine::Catalog& catalog, const Arguments& args) {
  const ListOptions options = OptionsOf(args).value_or(ListOptions{});
  const std::vector<model::FactoryEntry> found =
      model::Filtered(options.filter, catalog.Factories());
  if (!options.everyday) return wire::ToJson(wire::FactoryList{found});
  wire::EverydayList list;
  for (const model::InstalledGroup& group : model::EverydayAmong(found)) {
    for (const model::FactoryEntry* f : group.factories) {
      list.elements.push_back(
          {*f, std::string(group.title), model::WhatItDoes(*f)});
    }
  }
  return wire::ToJson(list);
}

const Command kCommands[]{
    {"version", "", NoOperands,
     [](engine::Catalog& c, const Arguments&) {
       return wire::ToJson(c.Version());
     }},
    {"list",
     " [--everyday] [--text <words>] [--role source|filter|sink]"
     " [--pads always|sometimes|request]"
     " [--domain video|audio|network|deepstream]",
     [](const Arguments& a) { return OptionsOf(a).has_value(); }, List},
    {"element", " <factory>", OneOperand,
     [](engine::Catalog& c, const Arguments& a) {
       const auto info = c.Factory(a[1]);
       if (const auto* why = std::get_if<std::string>(&info)) {
         return wire::ToJson(wire::ErrorReply{*why, gst::NotInstalled({a[1]})});
       }
       return wire::ToJson(std::get<model::FactoryInfo>(info));
     }},
    {"plugin-file", " <module>", OneOperand,
     [](engine::Catalog& c, const Arguments& a) {
       return answer(c.PluginFile(a[1]),
                     [](const auto& list) { return wire::FactoryList{list}; });
     }},
    {"compatible", " [--caps <caps>]",
     [](const Arguments& a) {
       return NoOperands(a) || (a.size() == 3 && a[1] == "--caps");
     },
     [](engine::Catalog& c, const Arguments& a) {
       return answer(
           c.Compatible(NoOperands(a) ? "" : a[2]),
           [](const auto& names) { return wire::CompatibleFactories{names}; });
     }},
    {"caps", " <caps>", OneOperand,
     [](engine::Catalog& c, const Arguments& a) {
       return wire::ToJson(c.Caps(a[1]));
     }},
};

const char* const kHelp = R"(Usage: gps-inspect <command> ...

Tells what elements there are, your own included.

  list [--text <words>] [--role source|filter|sink]
       [--pads always|sometimes|request]
       [--domain video|audio|network|deepstream]
       With words, the best come first.
  list --everyday ...         Only those one meets every day, by what one wants
                              to do, each with a few plain words
  element <factory>           Its pads and properties
  compatible [--caps <caps>]  The elements that take these caps
  caps <caps>                 Caps, read and written out
  plugin-file <module.so>     The elements in a plugin's file
  version                     GStreamer's

Examples
  gps-inspect list --everyday
  gps-inspect list --text webcam --role source

The answer is one line of JSON on stdout.
Exit: 0 answered, 1 GStreamer cannot start, 2 wrong arguments.
)";

std::string Usage() {
  std::string text = "gps-inspect";
  const char* separator = " ";
  for (const Command& c : kCommands) {
    text.append(separator).append(c.name).append(c.usage_suffix);
    separator = " | ";
  }
  return text;
}

int UsageError(os::JsonOut& out, const std::string& message) {
  std::fprintf(stderr, "%s\n", message.c_str());
  out.Line(wire::ToJson(wire::ErrorReply{message}));
  return 2;
}

}  // namespace

int main(int argc, char** argv) {
  if (os::Answered(argc, argv, kHelp, gst::LibraryVersion())) return 0;
  os::JsonOut out;
  const bool asks_version = argc == 2 && std::string(argv[1]) == "version";
  std::string why;
  if (!gst::Init(&argc, &argv, &why)) {
    std::fprintf(stderr, "GStreamer cannot start: %s\n", why.c_str());
    if (!asks_version) return 2;
    out.Line(
        wire::ToJson(wire::ErrorReply{"GStreamer cannot start: " + why +
                                      ". Check that GStreamer is installed."}));
    return 1;
  }
  const Arguments args(argv + 1, argv + argc);
  if (args.empty()) return UsageError(out, Usage());
  const auto command =
      std::find_if(std::begin(kCommands), std::end(kCommands),
                   [&](const Command& c) { return args.front() == c.name; });
  if (command == std::end(kCommands) || !command->accepts(args)) {
    return UsageError(out,
                      "unknown command or missing argument: " + args.front());
  }
  // The user's own elements; a file asked about is looked at alone.
  if (args.front() != "plugin-file") {
    gst::ScanPlugins(forge::Binaries(os::places().plugins));
  }
  engine::LocalEngine engine;
  out.Line(command->reply(engine, args));
  return 0;
}
