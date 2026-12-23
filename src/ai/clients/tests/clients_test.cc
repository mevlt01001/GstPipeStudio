// clients_test.cc – registering with AI clients, in a home folder of the test's
// own.
// SPDX-License-Identifier: MIT
#include "ai/clients/clients.h"

#include <sys/stat.h>

#include <cstdio>
#include <string>
#include <utility>

#include "os/files/files.h"
#include "testing/check.h"

namespace os = gps::os;
namespace testing = gps::testing;
using gps::ai::Client;
using gps::ai::ClientPlaces;
using gps::ai::Clients;
using gps::ai::Install;
using gps::ai::Uninstall;
using testing::Contains;

namespace {

const std::string kCommand = "/opt/gps \"x\"/bin/gps-mcp";
const char* const kAll[] = {"antigravity", "claude-desktop", "claude-code",
                            "codex"};

}  // namespace

int main() {
  os::TempFolder tmp("gps-v3-clients");
  const ClientPlaces places{tmp.path() + "/home", tmp.path() + "/plugin",
                            false};
  auto file = [&](const std::string& name) {
    return os::ReadFile(places.home + "/" + name).value_or("(none)");
  };
  auto put = [&](const std::string& name, const std::string& text) {
    GPS_CHECK(!os::WriteFileAtomic(places.home + "/" + name, text));
  };
  auto state = [&] {
    std::string out;
    for (const Client& c : Clients(places)) {
      out += std::string(out.empty() ? "" : " ") + (c.detected ? "d" : "-") +
             (!c.command.empty() ? "i" : "-");
    }
    return out;
  };
  auto set = [&](const std::string& id) {
    return Install(id, places, kCommand).value_or("");
  };
  auto unset = [&](const std::string& id) {
    return Uninstall(id, places).value_or("");
  };
  const std::string server =
      "\"gstpipestudio\": {\n            \"command\": \"/opt/gps "
      "\\\"x\\\"/bin/gps-mcp\"\n        }";

  std::puts("-- a machine with none of them");
  GPS_CHECK_EQ(state(), std::string("-- -- -- --"));
  for (const char* id : kAll) GPS_CHECK_EQ(unset(id), std::string());
  GPS_CHECK(!os::Exists(places.home));  // nothing to take out: nothing is made
  for (const char* id : kAll) GPS_CHECK_EQ(set(id), std::string());
  GPS_CHECK_EQ(state(), std::string("di di di di"));
  for (const char* name :
       {".gemini/config/mcp_config.json",
        ".config/Claude/claude_desktop_config.json", ".claude.json"}) {
    GPS_CHECK(Contains(file(name), server));
  }
  GPS_CHECK_EQ(file(".codex/config.toml"),
               std::string("[mcp_servers.gstpipestudio]\ncommand = \"/opt/gps "
                           "\\\"x\\\"/bin/gps-mcp\"\n"));
  for (const char* id : kAll) GPS_CHECK_EQ(unset(id), std::string());
  GPS_CHECK_EQ(state(), std::string("d- d- d- d-"));
  GPS_CHECK(set("none") == "there is no client none" &&
            Contains(Install("codex", places, "").value_or(""), "not named"));
  GPS_CHECK_EQ(
      Clients(places)[2].display_name + "|" + Clients(places)[2].config_path,
      "Claude Code|" + places.home + "/.claude.json");

  std::puts("-- JSON: what else is there stays, and in its order");
  put(".claude.json",
      R"({"z": 12345678901234567890, "a": [1.50, "ü"], "mcpServers": {"other": {"command": "x"}, "gstpipestudio": {"env": {"K": "v"}}}, "b": null})");
  chmod((places.home + "/.claude.json").c_str(), 0600);
  GPS_CHECK_EQ(state(),
               std::string("d- d- d- d-"));  // an entry with no command
  GPS_CHECK_EQ(set("claude-code"), std::string());
  const std::string after = file(".claude.json");
  GPS_CHECK(Contains(
      after,
      "{\n    \"z\": 12345678901234567890,\n    \"a\": [\n        1.50,\n      "
      "  \"ü\"\n    ],\n    \"mcpServers\": {\n        \"other\": {"));
  GPS_CHECK(
      Contains(after,
               "\"env\": {\n                \"K\": \"v\"\n            },\n   "
               "         \"command\": \"/opt") &&
      Contains(after, "\"b\": null"));
  struct stat st{};
  GPS_CHECK(stat((places.home + "/.claude.json").c_str(), &st) == 0 &&
            (st.st_mode & 0777) == 0600);
  const std::string mine =
      R"({"mcpServers":{"gstpipestudio":{"command":"/opt/gps \"x\"/bin/gps-mcp"}}})";
  put(".claude.json", mine);
  GPS_CHECK(set("claude-code").empty() &&
            file(".claude.json") == mine);  // nothing to change: not written
  GPS_CHECK(unset("claude-code").empty() &&
            !Contains(file(".claude.json"), "gstpipestudio"));

  std::puts("-- a file that is not right is not touched");
  for (const char* bad :
       {"{broken", "[1]", "// a comment\n{}", R"({"mcpServers": []})",
        R"({"mcpServers": {"gstpipestudio": "x"}})"}) {
    put(".claude.json", bad);
    GPS_CHECK(Contains(set("claude-code"), "it was left as it is"));
    GPS_CHECK_EQ(file(".claude.json"), std::string(bad));
    GPS_CHECK(Clients(places)[2].command.empty());
  }
  put(".claude.json", " \n");  // an empty one is
  GPS_CHECK(set("claude-code").empty() &&
            Clients(places)[2].command == kCommand);

  std::puts("-- Antigravity's old place");
  put(".gemini/config/plugins/gstpipestudio/mcp_config.json", mine);
  GPS_CHECK(
      set("antigravity").empty() &&
      !Contains(file(".gemini/config/plugins/gstpipestudio/mcp_config.json"),
                "command"));

  std::puts("-- TOML: one line of it");
  const std::string before =
      "# mine\r\nmodel = \"x\"\r\n\r\n[mcp_servers.other]\r\ncommand = "
      "\"y\"\r\n";
  const std::string section =
      "[mcp_servers.gstpipestudio] # the studio\nargs = [\"a\"]\n  "
      "command=\"old\"\nenabled = true\n\n[mcp_servers.gstpipestudio.env]\nK = "
      "\"v\"\n";
  const std::string rest =
      "\n[plugins.\"gstpipestudio@local\"]\ncommand = \"z\"";
  put(".codex/config.toml", before + "\n" + section + rest);
  GPS_CHECK_EQ(state().substr(9), std::string("di"));
  GPS_CHECK_EQ(set("codex"), std::string());
  std::string want = before + "\n" + section + rest + "\n";
  want.replace(want.find("  command=\"old\"\n"), 16,
               "command = \"/opt/gps \\\"x\\\"/bin/gps-mcp\"\n");
  GPS_CHECK_EQ(file(".codex/config.toml"), want);
  GPS_CHECK_EQ(unset("codex"), std::string());
  GPS_CHECK_EQ(file(".codex/config.toml"),
               before + "\n" + rest.substr(1) + "\n");
  put(".codex/config.toml",
      before + "[mcp_servers.gstpipestudio]\nenabled = true");
  GPS_CHECK(Clients(places)[3].command.empty() && set("codex").empty());
  const std::string quoted = Clients(places)[3].command;  // as TOML writes it
  GPS_CHECK_EQ(quoted, kCommand);
  GPS_CHECK_EQ(file(".codex/config.toml"),
               before +
                   "[mcp_servers.gstpipestudio]\ncommand = \"/opt/gps "
                   "\\\"x\\\"/bin/gps-mcp\"\nenabled = true\n");
  put(".codex/config.toml", before);
  GPS_CHECK(set("codex").empty() && unset("codex").empty() &&
            file(".codex/config.toml") == before);

  std::puts("-- the skills");
  for (const char* name :
       {"one/SKILL.md", "one/more/a.txt", "none/readme.txt"}) {
    GPS_CHECK(
        !os::WriteFileAtomic(places.agent_plugin + "/skills/" + name, name));
  }
  for (const auto& [id, folder] :
       {std::pair<std::string, std::string>{"claude-code", ".claude/skills/"},
        {"codex", ".agents/skills/"}}) {
    put(folder + "user/SKILL.md", "theirs");
    GPS_CHECK_EQ(set(id), std::string());
    GPS_CHECK(file(folder + "gstpipestudio-one/SKILL.md") == "one/SKILL.md" &&
              file(folder + "gstpipestudio-one/more/a.txt") ==
                  "one/more/a.txt");
    GPS_CHECK(!os::Exists(places.home + "/" + folder + "gstpipestudio-none"));
    GPS_CHECK_EQ(unset(id), std::string());
    GPS_CHECK(!os::Exists(places.home + "/" + folder + "gstpipestudio-one") &&
              file(folder + "user/SKILL.md") == "theirs");
  }
  ClientPlaces without = places;
  without.agent_plugin = "";
  GPS_CHECK(!Install("codex", without, kCommand) &&
            !os::Exists(places.home + "/.agents/skills/gstpipestudio-one"));
  return testing::Finish("clients_test");
}
