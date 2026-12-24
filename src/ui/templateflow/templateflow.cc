// templateflow.cc – see templateflow.h.
// SPDX-License-Identifier: MIT
#include "ui/templateflow/templateflow.h"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>

#include <QAction>
#include <QMenu>
#include <QObject>
#include <QPoint>
#include <QWidget>
#include <Qt>

#include "doc/templates/templates.h"
#include "os/files/files.h"
#include "qtui/prompt.h"

namespace gps::ui {

TemplateFlow::TemplateFlow(QWidget* window, qtui::Prompt& prompt, Kept kept,
                           Hooks hooks)
    : QObject(window),
      window_(window),
      prompt_(prompt),
      kept_(std::move(kept)),
      hooks_(std::move(hooks)) {}

bool TemplateFlow::InLibrary(const std::string& file) const {
  return std::ranges::find(kept_.libraries, os::FolderOf(file)) !=
         kept_.libraries.end();
}

QMenu* TemplateFlow::ShowMenu(const std::string& name, const QPoint& at) {
  const auto file = FileOf(name);
  if (!file) return nullptr;
  auto* menu = new QMenu(window_);
  menu->setAttribute(Qt::WA_DeleteOnClose);
  const auto add = [&](const char* text, void (TemplateFlow::*does)(
                                             const std::string&)) {
    connect(menu->addAction(text), &QAction::triggered, this,
            [this, does, name] { (this->*does)(name); });
  };
  add("Open", &TemplateFlow::Open);
  if (InLibrary(*file)) {
    add("Rename…", &TemplateFlow::Rename);
    add("Save a Copy…", &TemplateFlow::Export);
    menu->addSeparator();
    add("Move to Trash", &TemplateFlow::Remove);
  }
  menu->popup(at);
  return menu;
}

std::optional<std::string> TemplateFlow::FileOf(const std::string& name) {
  for (const auto& file : doc::TemplateFiles(hooks_.folder(), kept_.libraries)) {
    if (file.name == name) return file.path;
  }
  prompt_.ShowError("The template " + name + " is not there any more.");
  hooks_.changed();
  return std::nullopt;
}

void TemplateFlow::Done(const std::optional<std::string>& why,
                        const std::string& text) {
  why ? prompt_.ShowError(*why) : hooks_.say(text);
  hooks_.changed();
}

void TemplateFlow::Open(const std::string& name) {
  if (const auto file = FileOf(name)) hooks_.open(*file);
}

void TemplateFlow::Rename(const std::string& name) {
  const auto file = FileOf(name);
  if (!file) return;
  const auto to = prompt_.AskName(
      "Rename the template",
      "New name. A pipeline that uses it still looks for " + name, name);
  if (!to || *to == name) return;
  Done(doc::RenameTemplate(os::FolderOf(*file), name, *to),
       name + " is called " + *to + " now");
}

void TemplateFlow::Export(const std::string& name) {
  const auto file = FileOf(name);
  if (!file) return;
  const auto to = prompt_.AskSavePath();
  if (!to) return;
  Done(doc::ExportTemplate(os::FolderOf(*file), name, *to),
       "Saved a copy of " + name);
}

void TemplateFlow::Remove(const std::string& name) {
  const auto file = FileOf(name);
  if (!file) return;
  Done(doc::RemoveTemplate(os::FolderOf(*file), name, kept_.trash),
       name + " is in the trash now");
}

}  // namespace gps::ui
