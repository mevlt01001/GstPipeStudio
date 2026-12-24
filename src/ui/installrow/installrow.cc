// installrow.cc – see installrow.h.
// SPDX-License-Identifier: MIT
#include "ui/installrow/installrow.h"

#include <string>

#include <QApplication>
#include <QClipboard>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QWidget>

#include "qtui/words.h"

namespace gps::ui {
namespace {

constexpr const char* kCopy = "Copy the Command";

}  // namespace

InstallRow::InstallRow(QWidget* parent)
    : QWidget(parent), command_(new QLineEdit), copy_(new QPushButton(kCopy)) {
  command_->setReadOnly(true);
  command_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  command_->setAccessibleName("The command that installs what is missing");
  copy_->setAutoDefault(false);
  copy_->setToolTip("Paste it into a terminal: it installs what is missing");
  connect(copy_, &QPushButton::clicked, this, [this] {
    QApplication::clipboard()->setText(command_->text());
    copy_->setText("Copied");
  });
  auto* row = new QHBoxLayout(this);
  row->setContentsMargins(0, 0, 0, 0);
  row->addWidget(command_, 1);
  row->addWidget(copy_);
  hide();
}

void InstallRow::Show(const std::string& command) {
  command_->setText(qtui::Q(command));
  command_->setCursorPosition(0);
  copy_->setText(kCopy);
  setVisible(!command.empty());
}

std::string InstallRow::Command() const {
  return command_->text().toStdString();
}

}  // namespace gps::ui
