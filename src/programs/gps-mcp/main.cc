// main.cc – gps-mcp: the studio for an AI client, over the Model Context
// Protocol.
//   gps-mcp [--headless] [--audit-dir <folder>]
//   gps-mcp --client-status | --install-client <id|all> | --uninstall-client
//   <id|all>  [--home <folder>] [--command <path>]
//   gps-mcp --activity [--audit-dir <folder>]
// One JSON-RPC message a line on stdin and stdout; logs on stderr. It ends when
// stdin does, after everything asked was answered; SIGINT and SIGTERM end it at
// once. The second form serves nobody: it registers the first with AI clients.
// Exit: 0, 1 a client could not be registered, 2 usage. It reads arguments and
// wires the modules; it holds no rule.
// SPDX-License-Identifier: MIT
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "ai/audit/audit.h"
#include "ai/clients/clients.h"
#include "ai/tools/desk.h"
#include "ai/tools/tools.h"
#include "ai/transport/transport.h"
#include "doc/session/session.h"
#include "engine/supervisor/supervisor.h"
#include "forge/store/store.h"
#include "forge/workshop/workshop.h"
#include "gst/base/init.h"
#include "json/json.h"
#include "os/cli/cli.h"
#include "os/files/files.h"
#include "os/places/places.h"

namespace {

namespace ai = gps::ai;
namespace doc = gps::doc;
namespace engine = gps::engine;
namespace forge = gps::forge;
namespace gst = gps::gst;
namespace json = gps::json;
namespace os = gps::os;

const char* const kUsage =
    "Usage: gps-mcp [OPTIONS]\n\n"
    "Serves AI clients over the Model Context Protocol, on stdin and stdout.\n"
    "  --audit-dir <folder>         Where mcp_audit.jsonl is kept\n"
    "  --headless                   A document of its own, also when the "
    "studio's\n"
    "                               window is open\n"
    "  -h, --help                   This text\n\n"
    "Registering it with AI clients, in place of serving. <id>: antigravity,\n"
    "claude-desktop, claude-code or codex.\n"
    "  --client-status              Which are here, and with which it is "
    "registered\n"
    "  --install-client <id|all>    Registers it; all: with those that are "
    "here\n"
    "  --uninstall-client <id|all>  Takes it out again\n"
    "  --activity                   What they did here, the last thing "
    "first\n"
    "  --home <folder>              The user's folder, when it is another one\n"
    "  --command <path>             The program to register, when it is not "
    "this one\n";
// How long stopping may take: a build, the engine's workers; then nothing is
// left running behind.
constexpr std::int64_t kForceEndMs = 10'000;

struct Options {
  bool help = false, status = false, headless = false, activity = false;
  std::map<std::string, std::string> values{{"--audit-dir", ""},
                                            {"--install-client", ""},
                                            {"--uninstall-client", ""},
                                            {"--home", ""},
                                            {"--command", ""}};
  const std::string& operator[](const char* name) const {
    return values.at(name);
  }
};

std::optional<Options> OptionsIn(const std::vector<std::string>& arguments) {
  Options o;
  for (size_t i = 0; i < arguments.size(); ++i) {
    const std::string& a = arguments[i];
    const size_t equals = a.find('=');
    const auto option = o.values.find(a.substr(0, equals));
    if (a == "--help" || a == "-h") {
      o.help = true;
    } else if (a == "--client-status") {
      o.status = true;
    } else if (a == "--activity") {
      o.activity = true;
    } else if (option != o.values.end() && equals != std::string::npos) {
      option->second = a.substr(equals + 1);
    } else if (option != o.values.end() && i + 1 < arguments.size()) {
      option->second = arguments[++i];
    } else if (a == "--headless") {
      o.headless = true;
    } else {
      return std::nullopt;
    }
  }
  return o;
}

// ---- the clients

using Ids = std::vector<std::string>;

void Print(const json::Writer& out) {
  std::printf("%s\n", json::Indented(out.str()).c_str());
}

void List(json::Writer& out, const char* key, const Ids& ids) {
  out.Key(key).BeginArray();
  for (const std::string& id : ids) out.String(id);
  out.End();
}

int Status(const ai::ClientPlaces& places) {
  json::Writer out;
  out.BeginObject().Key("clients").BeginArray();
  for (const ai::Client& c : ai::Clients(places)) {
    out.BeginObject()
        .Key("id")
        .String(c.id)
        .Key("displayName")
        .String(c.display_name)
        .Key("configPath")
        .String(c.config_path);
    out.Key("detected")
        .Boolean(c.detected)
        .Key("installed")
        .Boolean(!c.command.empty())
        .Key("command")
        .String(c.command)
        .End();
  }
  out.End().End();
  Print(out);
  return 0;
}

// Registers one client or all of them (in: those that are here; out: those it
// is registered with), or takes it out.
int Change(const std::string& which, bool in, const ai::ClientPlaces& places,
           const std::string& command) {
  Ids changed, skipped;
  bool known = which == "all";
  for (const ai::Client& c : ai::Clients(places)) {
    if (which != "all" && which != c.id) continue;
    known = true;
    if (which == "all" && c.command.empty() && !(in && c.detected)) {
      skipped.push_back(c.id);
      continue;
    }
    if (const auto why = in ? ai::Install(c.id, places, command)
                            : ai::Uninstall(c.id, places)) {
      std::fprintf(stderr, "%s: %s\n", c.id.c_str(), why->c_str());
      return 1;
    }
    changed.push_back(c.id);
  }
  if (!known) {
    std::fprintf(stderr, "Unknown client '%s'\n%s", which.c_str(), kUsage);
    return 2;
  }
  json::Writer out;
  out.BeginObject().Key("ok").Boolean(true);
  List(out, in ? "installed" : "removed", changed);
  if (in) List(out, "skipped", skipped);
  out.End();
  Print(out);
  return 0;
}

int Clients(const Options& options) {
  const os::Places own = os::places();
  const bool elsewhere = !options["--home"].empty();
  const ai::ClientPlaces places{
      elsewhere ? os::AbsolutePath(options["--home"]) : own.home,
      own.agent_plugin, !elsewhere};
  if (options.status) return Status(places);
  const std::string& command = options["--command"];
  const bool in = !options["--install-client"].empty();
  return Change(options[in ? "--install-client" : "--uninstall-client"], in,
                places,
                command.empty() || command == "gps-mcp" ? own.mcp : command);
}

// ---- what they did

int Activity(const std::string& audit_folder) {
  constexpr size_t kMost = 50;
  const auto all = ai::AuditLog(audit_folder).Last(kMost);
  if (all.empty()) std::puts("No AI client has done anything here yet.");
  for (const ai::Done& done : all) {
    const std::time_t at = done.at;
    std::tm local{};
    localtime_r(&at, &local);
    char when[32];
    std::strftime(when, sizeof when, "%Y-%m-%d %H:%M", &local);
    std::printf("%s  %-14s %s\n", when, done.who.c_str(), done.told.c_str());
  }
  return 0;
}

// ---- the server

std::string AuditFolder(const Options& options) {
  const std::string& given = options["--audit-dir"];
  return given.empty() ? os::places().mcp_audit : given;
}

int Serve(const std::string& audit_folder, bool headless) {
  os::JsonOut out;
  std::string why;
  if (!gst::Init(nullptr, nullptr, &why)) {  // doc.templates reads caps with it
    std::fprintf(stderr, "GStreamer cannot start: %s\n", why.c_str());
    return 2;
  }
  os::CatchStopSignals(kForceEndMs);

  const os::Places places = os::places();
  engine::SupervisorEngine engine(
      {places.worker, {forge::Binaries(places.plugins)}});
  doc::Session session(engine, places.TemplateLibraries(), places.projects);
  ai::AuditLog log(audit_folder);
  forge::Workshop workshop(engine, {places.plugins, places.element_sdk});
  ai::Desk desk(session, headless ? "" : places.window);
  ai::Server server({session, engine, workshop, places.package_kit, &desk}, log,
                    os::Version());
  ai::Serve(
      0, [&](const std::string& line) { out.Line(line); },
      [&](const ai::Request& request, const std::function<bool()>& stop) {
        return server.answer(request, stop);
      },
      os::StopRequested);
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  if (os::Answered(argc, argv, kUsage, gst::LibraryVersion())) return 0;
  const auto options =
      OptionsIn(std::vector<std::string>(argv + 1, argv + argc));
  if (!options) {
    std::fprintf(stderr, "%s", kUsage);
    return 2;
  }
  if (options->help) {
    std::printf("%s", kUsage);
    return 0;
  }
  if (options->status || !(*options)["--install-client"].empty() ||
      !(*options)["--uninstall-client"].empty()) {
    return Clients(*options);
  }
  if (options->activity) return Activity(AuditFolder(*options));
  return Serve(AuditFolder(*options), options->headless);
}
