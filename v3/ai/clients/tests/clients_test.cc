// clients_test.cc – registering with AI clients, in a home folder of the test's
// own.
// SPDX-License-Identifier: MIT
#include "ai/clients/clients.h"

#include <sys/stat.h>

#include "os/files/files.h"
#include "testing/check.h"

using namespace gps;
using namespace gps::ai;
using testing::contains;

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
    return os::readFile(places.home + "/" + name).value_or("(none)");
  };
  auto put = [&](const std::string& name, const std::string& text) {
    CHECK(!os::writeFileAtomic(places.home + "/" + name, text));
  };
  auto state = [&] {
    std::string out;
    for (const Client& c : clients(places))
      out += std::string(out.empty() ? "" : " ") + (c.detected ? "d" : "-") +
             (c.installed ? "i" : "-");
    return out;
  };
  auto set = [&](const std::string& id) {
    return install(id, places, kCommand).value_or("");
  };
  auto unset = [&](const std::string& id) {
    return uninstall(id, places).value_or("");
  };
  const std::string server =
      "\"gstpipestudio\": {\n            \"command\": \"/opt/gps "
      "\\\"x\\\"/bin/gps-mcp\"\n        }";

  std::puts("-- a machine with none of them");
  CHECK_EQ(state(), std::string("-- -- -- --"));
  for (const char* id : kAll) CHECK_EQ(unset(id), std::string());
  CHECK(!os::exists(places.home));  // nothing to take out: nothing is made
  for (const char* id : kAll) CHECK_EQ(set(id), std::string());
  CHECK_EQ(state(), std::string("di di di di"));
  for (const char* name :
       {".gemini/config/mcp_config.json",
        ".config/Claude/claude_desktop_config.json", ".claude.json"})
    CHECK(contains(file(name), server));
  CHECK_EQ(file(".codex/config.toml"),
           std::string("[mcp_servers.gstpipestudio]\ncommand = \"/opt/gps "
                       "\\\"x\\\"/bin/gps-mcp\"\n"));
  for (const char* id : kAll) CHECK_EQ(unset(id), std::string());
  CHECK_EQ(state(), std::string("d- d- d- d-"));
  CHECK(set("none") == "there is no client none" &&
        contains(install("codex", places, "").value_or(""), "not named"));
  CHECK_EQ(clients(places)[2].displayName + "|" + clients(places)[2].configPath,
           "Claude Code|" + places.home + "/.claude.json");

  std::puts("-- JSON: what else is there stays, and in its order");
  put(".claude.json",
      R"({"z": 12345678901234567890, "a": [1.50, "ü"], "mcpServers": {"other": {"command": "x"}, "gstpipestudio": {"env": {"K": "v"}}}, "b": null})");
  chmod((places.home + "/.claude.json").c_str(), 0600);
  CHECK_EQ(state(), std::string("d- d- d- d-"));  // an entry with no command
  CHECK_EQ(set("claude-code"), std::string());
  const std::string after = file(".claude.json");
  CHECK(contains(
      after,
      "{\n    \"z\": 12345678901234567890,\n    \"a\": [\n        1.50,\n      "
      "  \"ü\"\n    ],\n    \"mcpServers\": {\n        \"other\": {"));
  CHECK(contains(after,
                 "\"env\": {\n                \"K\": \"v\"\n            },\n   "
                 "         \"command\": \"/opt") &&
        contains(after, "\"b\": null"));
  struct stat st{};
  CHECK(stat((places.home + "/.claude.json").c_str(), &st) == 0 &&
        (st.st_mode & 0777) == 0600);
  const std::string mine =
      R"({"mcpServers":{"gstpipestudio":{"command":"/opt/gps \"x\"/bin/gps-mcp"}}})";
  put(".claude.json", mine);
  CHECK(set("claude-code").empty() &&
        file(".claude.json") == mine);  // nothing to change: not written
  CHECK(unset("claude-code").empty() &&
        !contains(file(".claude.json"), "gstpipestudio"));

  std::puts("-- a file that is not right is not touched");
  for (const char* bad :
       {"{broken", "[1]", "// a comment\n{}", R"({"mcpServers": []})",
        R"({"mcpServers": {"gstpipestudio": "x"}})"}) {
    put(".claude.json", bad);
    CHECK(contains(set("claude-code"), "it was left as it is"));
    CHECK_EQ(file(".claude.json"), std::string(bad));
    CHECK(!clients(places)[2].installed);
  }
  put(".claude.json", " \n");  // an empty one is
  CHECK(set("claude-code").empty() && clients(places)[2].installed);

  std::puts("-- Antigravity's old place");
  put(".gemini/config/plugins/gstpipestudio/mcp_config.json", mine);
  CHECK(set("antigravity").empty() &&
        !contains(file(".gemini/config/plugins/gstpipestudio/mcp_config.json"),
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
  CHECK_EQ(state().substr(9), std::string("di"));
  CHECK_EQ(set("codex"), std::string());
  std::string want = before + "\n" + section + rest + "\n";
  want.replace(want.find("  command=\"old\"\n"), 16,
               "command = \"/opt/gps \\\"x\\\"/bin/gps-mcp\"\n");
  CHECK_EQ(file(".codex/config.toml"), want);
  CHECK_EQ(unset("codex"), std::string());
  CHECK_EQ(file(".codex/config.toml"), before + "\n" + rest.substr(1) + "\n");
  put(".codex/config.toml",
      before + "[mcp_servers.gstpipestudio]\nenabled = true");
  CHECK(clients(places)[3].installed == false && set("codex").empty());
  CHECK_EQ(file(".codex/config.toml"),
           before +
               "[mcp_servers.gstpipestudio]\ncommand = \"/opt/gps "
               "\\\"x\\\"/bin/gps-mcp\"\nenabled = true\n");
  put(".codex/config.toml", before);
  CHECK(set("codex").empty() && unset("codex").empty() &&
        file(".codex/config.toml") == before);

  std::puts("-- the skills");
  for (const char* name : {"one/SKILL.md", "one/more/a.txt", "none/readme.txt"})
    CHECK(!os::writeFileAtomic(places.agentPlugin + "/skills/" + name, name));
  for (const auto& [id, folder] :
       {std::pair<std::string, std::string>{"claude-code", ".claude/skills/"},
        {"codex", ".agents/skills/"}}) {
    put(folder + "user/SKILL.md", "theirs");
    CHECK_EQ(set(id), std::string());
    CHECK(file(folder + "gstpipestudio-one/SKILL.md") == "one/SKILL.md" &&
          file(folder + "gstpipestudio-one/more/a.txt") == "one/more/a.txt");
    CHECK(!os::exists(places.home + "/" + folder + "gstpipestudio-none"));
    CHECK_EQ(unset(id), std::string());
    CHECK(!os::exists(places.home + "/" + folder + "gstpipestudio-one") &&
          file(folder + "user/SKILL.md") == "theirs");
  }
  ClientPlaces without = places;
  without.agentPlugin = "";
  CHECK(!install("codex", without, kCommand) &&
        !os::exists(places.home + "/.agents/skills/gstpipestudio-one"));
  return testing::finish("clients_test");
}
