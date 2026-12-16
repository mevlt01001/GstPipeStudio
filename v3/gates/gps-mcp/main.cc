// main.cc – gps-mcp: the studio for an AI client, over the Model Context
// Protocol (docs/v3/step6-studio-mcp.md §4.5).
//   gps-mcp [--headless] [--audit-dir <folder>]
//   gps-mcp --client-status | --install-client <id|all> | --uninstall-client
//   <id|all>  [--home <folder>] [--command <path>]
// One JSON-RPC message a line on stdin and stdout; logs on stderr. It ends when
// stdin does, after everything asked was answered; SIGINT and SIGTERM end it at
// once. The second form serves nobody: it registers the first with AI clients.
// Exit: 0, 1 a client could not be registered, 2 usage.
// A gate: it reads arguments and wires the modules; it holds no rule.
// SPDX-License-Identifier: MIT
#include <cstdint>
#include <cstdio>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "ai/audit/audit.h"
#include "ai/clients/clients.h"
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
    "  --headless                   Nothing: it is so always\n"
    "  -h, --help                   This text\n\n"
    "Registering it with AI clients (antigravity, claude-desktop, claude-code, "
    "codex), in place of serving:\n"
    "  --client-status              Which are here, and with which it is "
    "registered\n"
    "  --install-client <id|all>    Registers it; all: with those that are "
    "here\n"
    "  --uninstall-client <id|all>  Takes it out again\n"
    "  --home <folder>              The user's folder, when it is another one\n"
    "  --command <path>             The program to register, when it is not "
    "this one\n";
// How long stopping may take: a build, the engine's workers; then nothing is
// left running behind.
constexpr std::int64_t kForceEndMs = 10'000;

struct Options {
  bool help = false, status = false;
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
    } else if (option != o.values.end() && equals != std::string::npos) {
      option->second = a.substr(equals + 1);
    } else if (option != o.values.end() && i + 1 < arguments.size()) {
      option->second = arguments[++i];
    } else if (a != "--headless") {
      return std::nullopt;
    }
  }
  return o;
}

// ---- the clients

using Ids = std::vector<std::string>;

void print(const json::Writer& out) {
  std::printf("%s\n", json::indented(out.str()).c_str());
}

void list(json::Writer& out, const char* key, const Ids& ids) {
  out.key(key).BeginArray();
  for (const std::string& id : ids) out.string(id);
  out.end();
}

int status(const ai::ClientPlaces& places) {
  json::Writer out;
  out.BeginObject().key("clients").BeginArray();
  for (const ai::Client& c : ai::clients(places)) {
    out.BeginObject()
        .key("id")
        .string(c.id)
        .key("displayName")
        .string(c.display_name)
        .key("configPath")
        .string(c.config_path);
    out.key("detected")
        .boolean(c.detected)
        .key("installed")
        .boolean(c.installed)
        .end();
  }
  out.end().end();
  print(out);
  return 0;
}

// Registers one client or all of them (in: those that are here; out: those it
// is registered with), or takes it out.
int change(const std::string& which, bool in, const ai::ClientPlaces& places,
           const std::string& command) {
  Ids changed, skipped;
  bool known = which == "all";
  for (const ai::Client& c : ai::clients(places)) {
    if (which != "all" && which != c.id) continue;
    known = true;
    if (which == "all" && !c.installed && !(in && c.detected)) {
      skipped.push_back(c.id);
      continue;
    }
    if (const auto why = in ? ai::install(c.id, places, command)
                            : ai::uninstall(c.id, places)) {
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
  out.BeginObject().key("ok").boolean(true);
  list(out, in ? "installed" : "removed", changed);
  if (in) list(out, "skipped", skipped);
  out.end();
  print(out);
  return 0;
}

int clients(const Options& options) {
  const os::Places own = os::places();
  const bool elsewhere = !options["--home"].empty();
  const ai::ClientPlaces places{
      elsewhere ? os::AbsolutePath(options["--home"]) : own.home,
      own.agent_plugin, !elsewhere};
  if (options.status) return status(places);
  const std::string& command = options["--command"];
  const bool in = !options["--install-client"].empty();
  return change(
      options[in ? "--install-client" : "--uninstall-client"], in, places,
      command.empty() || command == "gps-mcp" ? os::ProgramFolder() + "/gps-mcp"
                                              : command);
}

// ---- the server

int serve(const std::string& audit_folder) {
  os::JsonOut out;
  std::string why;
  if (!gst::init(nullptr, nullptr, &why)) {  // doc.templates reads caps with it
    std::fprintf(stderr, "GStreamer cannot start: %s\n", why.c_str());
    return 2;
  }
  os::CatchStopSignals(kForceEndMs);

  const os::Places places = os::places();
  std::vector<std::string> libraries = places.template_path;
  libraries.push_back(places.templates);
  engine::SupervisorEngine engine(
      {places.worker, {forge::binaries(places.plugins)}});
  doc::Session session(engine, libraries);
  ai::AuditLog log(audit_folder.empty() ? places.mcp_audit : audit_folder);
  forge::Workshop workshop(engine, {places.plugins, places.element_sdk});
  ai::Server server({session, engine, workshop, places.package_kit}, log,
                    GPS_VERSION);
  ai::serve(
      0, [&](const std::string& line) { out.line(line); },
      [&](const ai::Request& request, const std::function<bool()>& stop) {
        return server.answer(request, stop);
      },
      os::StopRequested);
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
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
    return clients(*options);
  }
  return serve((*options)["--audit-dir"]);
}
