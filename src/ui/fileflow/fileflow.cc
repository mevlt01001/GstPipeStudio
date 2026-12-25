// fileflow.cc – see fileflow.h.
// SPDX-License-Identifier: MIT
#include "ui/fileflow/fileflow.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include <QClipboard>
#include <QGuiApplication>
#include <QString>

#include "doc/importing/importing.h"
#include "doc/launchtext/launchtext.h"
#include "doc/session/session.h"
#include "doc/sharelink/sharelink.h"
#include "engine/api/api.h"
#include "engine/policy/policy.h"
#include "model/graph/graph.h"
#include "model/plan/plan.h"
#include "qtui/background.h"
#include "qtui/prompt.h"

namespace gps::ui {

FileFlow::FileFlow(doc::Session& session, engine::Engine& engine,
                   qtui::Prompt& prompt, qtui::Background& background,
                   Hooks hooks)
    : session_(session),
      engine_(engine),
      prompt_(prompt),
      background_(background),
      hooks_(std::move(hooks)) {}

void FileFlow::Cancel() {
  if (reading_) reading_->Cancel();
}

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

void FileFlow::Open(const std::string& path) {
  Replace(path, &doc::Session::Open, From::kFile);
}

void FileFlow::OpenCopy(const std::string& path) {
  Replace(path, &doc::Session::OpenCopy, From::kCopy);
}

void FileFlow::Replace(const std::string& path, Opening open, From from) {
  if (!AskDiscard()) return;
  session_.New();  // what was there is let go: Open does not go over it
  if (auto why = (session_.*open)(path)) prompt_.ShowError(*why);
  hooks_.opened(from);
}

bool FileFlow::Import() {
  const std::string copied = QGuiApplication::clipboard()->text().toStdString();
  return Ask(Takes(copied) ? copied : "", "");
}

bool FileFlow::Ask(const std::string& suggested, const std::string& why) {
  const auto text = prompt_.AskLines(
      "New from gst-launch",
      why.empty() ? "Paste a gst-launch-1.0 command, or a link to a pipeline."
                  : why,
      suggested);
  return text && ImportText(*text);
}

bool FileFlow::Takes(const std::string& text) {
  return doc::IsLink(text) || doc::LooksLikeLaunch(text);
}

bool FileFlow::ImportText(const std::string& text) {
  if (doc::IsLink(text)) return OpenLink(text);
  if (doc::NormalizeLaunch(text).empty()) {
    return Ask(text, "There is no pipeline in it.");
  }
  if (!AskDiscard()) return false;
  Read(
      text, engine::policy::kStudioProbeMs, [this] { session_.New(); },
      [this, text](const std::string& why) {
        if (!Ask(text, "It cannot be read: " + why)) hooks_.refused();
      });
  return true;
}

bool FileFlow::OpenLink(const std::string& link) {
  const auto shown = doc::FromLink(link);
  if (const auto* why = std::get_if<std::string>(&shown)) {
    return Ask(link, *why);
  }
  if (!AskDiscard()) return false;
  session_.New();
  Take(std::get<model::Graph>(shown), From::kLink);
  return true;
}

void FileFlow::Take(const model::Graph& graph, From from) {
  session_.Edit([&](model::Graph& g) -> std::optional<std::string> {
    g = graph;
    return std::nullopt;
  });
  hooks_.opened(from);
}

void FileFlow::Begin(const std::string& launch) {
  Read(
      launch, 0, [] {},
      [this](const std::string& why) { prompt_.ShowError(why); });
}

void FileFlow::Read(const std::string& launch, std::int64_t probe_ms,
                    const std::function<void()>& before,
                    const std::function<void(const std::string&)>& refused) {
  auto imported =
      std::make_shared<std::variant<model::Imported, std::string>>();
  if (reading_) reading_->Cancel();  // this one is wanted in its place
  const auto cancel = reading_ = std::make_shared<engine::CancelToken>();
  hooks_.busy(+1);
  background_.Run(
      [&engine = engine_, cancel, imported, launch, probe_ms] {
        *imported = engine.Import(launch, probe_ms, *cancel);
      },
      [this, cancel, imported, before, refused] {
        const bool latest = reading_ == cancel;
        if (latest) reading_.reset();
        hooks_.busy(-1);
        if (cancel->cancelled()) {  // asked for: not an error
          if (latest) hooks_.refused();
          return;
        }
        if (const auto* why = std::get_if<std::string>(&*imported)) {
          refused(*why);
          return;
        }
        before();
        Take(doc::GraphOf(std::get<model::Imported>(*imported)),
             From::kCommand);
      });
}

bool FileFlow::Save() {
  if (session_.path().empty()) return SaveAs();
  if (session_.ChangedOnDisk()) {
    hooks_.changed_on_disk();
    return false;
  }
  if (auto why = session_.Save("", false)) {
    prompt_.ShowError(*why);
    return false;
  }
  hooks_.saved();
  return true;
}

std::optional<std::string> FileFlow::SaveTo(const std::string& path,
                                            bool overwrite) {
  if (auto why = session_.Save(path, overwrite)) return why;
  hooks_.saved();
  return std::nullopt;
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
  const auto name = prompt_.AskName("Save as template", "Template name", "");
  if (!name) return;
  if (auto why = session_.SaveTemplate(*name, false)) {
    prompt_.ShowError(*why);
    return;
  }
  hooks_.say("Saved as template " + *name);
  hooks_.saved();
}

}  // namespace gps::ui
