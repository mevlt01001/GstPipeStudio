// askflow.cc – see askflow.h.
// SPDX-License-Identifier: MIT
#include "ui/askflow/askflow.h"

#include <algorithm>
#include <string>
#include <vector>

#include <QClipboard>
#include <QGuiApplication>
#include <QLocale>
#include <QString>

#include "ai/clients/clients.h"
#include "ai/handoff/handoff.h"

namespace gps::ui {
namespace {

// The desktop's; "": English, or not known.
std::string Language() {
  const QLocale::Language language = QLocale::system().language();
  if (language == QLocale::C || language == QLocale::English) return "";
  return QLocale::languageToString(language).toStdString();
}

}  // namespace

void AskFlow::Ask(const std::vector<ai::Trouble>& troubles) {
  if (clients_.program.empty()) {
    prompt_.ShowError(
        "gps-mcp, through which an AI helper sees the pipeline, is not "
        "installed. Install GstPipeStudio again.");
    return;
  }
  const std::string question = ai::QuestionOf(troubles, Language());
  if (clients_.app_here && clients_.app_here()) {
    if (!Connect() || !LetIn()) return;
    prompt_.ShowAddress(ai::AppAddress(question));
    hooks_.say(std::string(ai::kAppName) +
               " opens with your question. Send it there, and watch the "
               "pipeline here");
    return;
  }
  const std::vector<ai::Client> all = ai::Clients(clients_.places);
  const auto connected =
      std::ranges::find(all, clients_.program, &ai::Client::command);
  if (connected == all.end()) {
    hooks_.settings();
    hooks_.say("Connect an AI helper first, then ask again");
    return;
  }
  if (!LetIn()) return;
  QGuiApplication::clipboard()->setText(QString::fromStdString(question));
  hooks_.say("The question is copied. Paste it into a new chat in " +
             connected->display_name);
}

bool AskFlow::Connect() {
  const std::vector<ai::Client> all = ai::Clients(clients_.places);
  const auto app =
      std::ranges::find(all, std::string(ai::kAppClient), &ai::Client::id);
  if (app == all.end()) return false;
  if (app->command == clients_.program) return true;
  const std::string name = ai::kAppName;
  std::string text =
      name +
      " will be able to see the pipeline you have open and to change it. Each "
      "change can be undone, and Settings ends it.";
  if (!app->command.empty()) {
    text += "\n\nIt uses another studio now: " + app->command;
  }
  if (!prompt_.AskWhether("Connect " + name + "?", text, "Connect and Ask")) {
    return false;
  }
  if (const auto why =
          ai::Install(app->id, clients_.places, clients_.program)) {
    prompt_.ShowError(name + " was not connected: " + *why);
    return false;
  }
  return true;
}

bool AskFlow::LetIn() {
  if (hooks_.let()) return true;
  if (!prompt_.AskWhether("Let AI helpers work here?",
                          "You have turned off that they work in this window. "
                          "They need it to see this pipeline.",
                          "Let Them")) {
    return false;
  }
  hooks_.let_them();
  return hooks_.let();
}

}  // namespace gps::ui
