// askflow_test.cc – from a trouble to an AI app: what is asked, what opens.
// SPDX-License-Identifier: MIT
#include "ui/askflow/askflow.h"

#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>

#include <QApplication>
#include <QClipboard>

#include "ai/clients/clients.h"
#include "ai/handoff/handoff.h"
#include "os/files/files.h"
#include "qtui/tests/silent.h"
#include "testing/check.h"

using gps::testing::Contains;
using gps::ui::AskFlow;
namespace os = gps::os;

namespace {

struct Asked : gps::testing::Silent {
  std::vector<std::string> asked;
  bool yes = true;
  bool AskWhether(const std::string& title, const std::string& text,
                  const std::string&) override {
    asked.push_back(title + " " + text);
    return yes;
  }
};

}  // namespace

int main(int argc, char** argv) {
  const QApplication app(argc, argv);
  const os::TempFolder folder("askflow");
  const std::string& home = folder.path();
  const std::string claude = home + "/.claude.json";
  Asked prompt;
  bool here = true, let = true;
  int settings = 0;
  std::string said;
  const AskFlow::Hooks hooks{[&] { return let; }, [&] { let = true; },
                             [&] { ++settings; },
                             [&](const std::string& text) { said = text; }};
  AskFlow ask(prompt,
              {{home, "", false}, "/here/gps-mcp", [&] { return here; }},
              hooks);
  const std::vector<gps::ai::Trouble> stuck = {{"dec", "Stuck."}};

  std::puts("-- no to the connection: nothing is written, nothing opens");
  prompt.yes = false;
  ask.Ask(stuck);
  GPS_CHECK(prompt.asked.size() == 1 && prompt.shown.empty() &&
            !os::Exists(claude));

  std::puts("-- yes: connected, and the app opens with the trouble");
  prompt.yes = true;
  ask.Ask(stuck);
  GPS_CHECK(Contains(*os::ReadFile(claude), "/here/gps-mcp"));
  GPS_CHECK(prompt.shown.size() == 1 &&
            prompt.shown[0].starts_with("claude://code/new?q=") &&
            Contains(prompt.shown[0], "dec%3A%20Stuck."));
  GPS_CHECK(Contains(said, "Claude opens"));

  std::puts("-- connected: no more questions; another studio's is named");
  prompt.asked.clear();
  ask.Ask({});
  GPS_CHECK(prompt.asked.empty() && prompt.shown.size() == 2);
  GPS_CHECK(!os::WriteFileAtomic(
      claude, R"({"mcpServers":{"gstpipestudio":{"command":"/other"}}})"));
  ask.Ask({});
  GPS_CHECK(prompt.asked.size() == 1 && Contains(prompt.asked[0], "/other"));

  std::puts("-- turned off in the window: asked for, and turned on");
  let = false;
  prompt.yes = false;
  ask.Ask({});
  GPS_CHECK(!let && prompt.shown.size() == 3);
  prompt.yes = true;
  ask.Ask({});
  GPS_CHECK(let && prompt.shown.size() == 4);

  std::puts("-- a file that cannot be read is left alone, and said");
  GPS_CHECK(!os::WriteFileAtomic(claude, "{broken"));
  ask.Ask({});
  GPS_CHECK(prompt.errors.size() == 1 && prompt.shown.size() == 4 &&
            *os::ReadFile(claude) == "{broken");

  std::puts("-- no such app: Settings, or the question to paste");
  here = false;
  ask.Ask(stuck);
  GPS_CHECK_EQ(settings, 1);
  GPS_CHECK(!os::WriteFileAtomic(home + "/.codex/config.toml", "") &&
            !gps::ai::Install("codex", {home, "", false}, "/here/gps-mcp"));
  ask.Ask(stuck);
  GPS_CHECK(settings == 1 && Contains(said, "Codex") &&
            QApplication::clipboard()->text().contains("dec: Stuck."));

  std::puts("-- without gps-mcp nothing can be asked");
  AskFlow bare(prompt, {}, hooks);
  bare.Ask(stuck);
  GPS_CHECK_EQ(prompt.errors.size(), std::size_t{2});
  return gps::testing::Finish("askflow_test");
}
