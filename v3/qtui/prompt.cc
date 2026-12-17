// prompt.cc – see prompt.h.
// SPDX-License-Identifier: MIT
#include "qtui/prompt.h"

#include <optional>
#include <string>

#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QString>
#include <QWidget>

namespace gps::qtui {
namespace {

constexpr const char* kConfFilter = "Pipelines (*.conf)";

std::optional<std::string> Path(const QString& chosen, std::string& folder) {
  if (chosen.isEmpty()) return std::nullopt;
  folder = QFileInfo(chosen).absolutePath().toStdString();
  return chosen.toStdString();
}

}  // namespace

SaveAnswer DialogPrompt::AskSave(const std::string& name) {
  const auto answer = QMessageBox::question(
      parent_, "Unsaved changes",
      QString::fromStdString(name) + " has changes that are not saved.",
      QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
      QMessageBox::Save);
  if (answer == QMessageBox::Save) return SaveAnswer::kSave;
  if (answer == QMessageBox::Discard) return SaveAnswer::kDontSave;
  return SaveAnswer::kCancel;
}

void DialogPrompt::ShowError(const std::string& text) {
  QMessageBox::warning(parent_, "GstPipeStudio", QString::fromStdString(text));
}

std::optional<std::string> DialogPrompt::AskName(const std::string& title,
                                                 const std::string& label) {
  bool ok = false;
  const QString text = QInputDialog::getText(
      parent_, QString::fromStdString(title), QString::fromStdString(label),
      QLineEdit::Normal, "", &ok);
  if (!ok || text.trimmed().isEmpty()) return std::nullopt;
  return text.trimmed().toStdString();
}

std::optional<std::string> DialogPrompt::AskLines(const std::string& title,
                                                  const std::string& label) {
  bool ok = false;
  const QString text =
      QInputDialog::getMultiLineText(parent_, QString::fromStdString(title),
                                     QString::fromStdString(label), "", &ok);
  if (!ok || text.trimmed().isEmpty()) return std::nullopt;
  return text.toStdString();
}

std::optional<std::string> DialogPrompt::AskOpenPath() {
  return Path(
      QFileDialog::getOpenFileName(
          parent_, "Open", QString::fromStdString(folder_), kConfFilter),
      folder_);
}

std::optional<std::string> DialogPrompt::AskSavePath() {
  QString chosen = QFileDialog::getSaveFileName(
      parent_, "Save as", QString::fromStdString(folder_), kConfFilter);
  if (!chosen.isEmpty() && QFileInfo(chosen).suffix().isEmpty()) {
    chosen += ".conf";
  }
  return Path(chosen, folder_);
}

}  // namespace gps::qtui
