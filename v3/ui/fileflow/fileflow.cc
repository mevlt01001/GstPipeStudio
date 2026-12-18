// fileflow.cc – see fileflow.h.
// SPDX-License-Identifier: MIT
#include "ui/fileflow/fileflow.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include "doc/importing/importing.h"
#include "doc/launchtext/launchtext.h"
#include "doc/session/session.h"
#include "engine/api/api.h"
#include "model/graph/graph.h"
#include "model/plan/plan.h"
#include "qtui/background.h"
#include "qtui/prompt.h"

namespace gps::ui {
namespace {

// As the MCP's add_gst_launch: played this long, pads that come later are
// found.
constexpr std::int64_t kImportProbeMs = 1000;

}  // namespace

FileFlow::FileFlow(doc::Session& session, engine::Engine& engine,
                   qtui::Prompt& prompt, qtui::Background& background,
                   Hooks hooks)
    : session_(session),
      engine_(engine),
      prompt_(prompt),
      background_(background),
      hooks_(std::move(hooks)) {}

bool FileFlow::AskDiscard() {
  if (!session_.modified()) return true;
  const std::string& path = session_.path();
  switch (prompt_.AskSave(path.empty() ? "Untitled" : path)) {
    case qtui::SaveAnswer::kSave:
      return Save();
    case qtui::SaveAnswer::kDontSave:
      return true;
    case qtui::SaveAnswer::kCancel:
      return false;
  }
  return false;
}

void FileFlow::New() {
  if (!AskDiscard()) return;
  session_.New();
  hooks_.opened();
}

void FileFlow::Open(const std::string& path) {
  if (!AskDiscard()) return;
  session_.New();  // what was there is let go: Open does not go over it
  if (auto why = session_.Open(path)) prompt_.ShowError(*why);
  hooks_.opened();
}

void FileFlow::OpenAsked() {
  if (!AskDiscard()) return;
  if (const auto path = prompt_.AskOpenPath()) Open(*path);
}

void FileFlow::Import() {
  const auto text = prompt_.AskLines(
      "Import gst-launch",
      "A gst-launch-1.0 command or pipeline; lines may go on with \\");
  if (!text) return;
  const std::string launch = doc::NormalizeLaunch(*text);
  if (launch.empty()) {
    prompt_.ShowError("There is no pipeline in it");
    return;
  }
  if (!AskDiscard()) return;
  auto imported =
      std::make_shared<std::variant<model::Imported, std::string>>();
  hooks_.busy(+1);
  background_.Run(
      [this, imported, launch] {
        *imported = engine_.Import(launch, kImportProbeMs);
      },
      [this, imported] {
        hooks_.busy(-1);
        if (const auto* why = std::get_if<std::string>(&*imported)) {
          prompt_.ShowError("Cannot import it: " + *why);
          return;
        }
        session_.New();
        const model::Graph graph =
            doc::GraphOf(std::get<model::Imported>(*imported));
        session_.Edit([&](model::Graph& g) -> std::optional<std::string> {
          g = graph;
          return std::nullopt;
        });
        hooks_.opened();
      });
}

bool FileFlow::Save() {
  if (session_.path().empty()) return SaveAs();
  if (auto why = session_.Save("", false)) {
    prompt_.ShowError(*why);
    return false;
  }
  hooks_.saved();
  return true;
}

bool FileFlow::SaveAs() {
  const auto path = prompt_.AskSavePath();
  if (!path) return false;
  if (auto why = session_.Save(*path, true)) {  // the dialog asked about it
    prompt_.ShowError(*why);
    return false;
  }
  hooks_.saved();  // and the templates beside it
  return true;
}

void FileFlow::SaveTemplate() {
  const auto name = prompt_.AskName("Save as template", "Template name");
  if (!name) return;
  if (auto why = session_.SaveTemplate(*name, false)) {
    prompt_.ShowError(*why);
    return;
  }
  hooks_.say("Saved as template " + *name);
  hooks_.saved();
}

}  // namespace gps::ui
