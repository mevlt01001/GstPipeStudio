// logpane.cc – see logpane.h.
// SPDX-License-Identifier: MIT
#include "ui/panes/logpane.h"

#include <cstdio>
#include <string>

#include <QEvent>
#include <QKeyEvent>
#include <QKeySequence>
#include <QPlainTextEdit>
#include <QString>
#include <QVBoxLayout>
#include <QWidget>

#include "engine/api/api.h"
#include "qtui/theme.h"

namespace gps::ui {
namespace {

constexpr int kMaxLines = 5000;  // a long run keeps its last ones

std::string EndText(engine::RunResult::End end) {
  using End = engine::RunResult::End;
  switch (end) {
    case End::kEos:
      return "Ended: end of stream";
    case End::kInterrupted:
      return "Stopped";
    case End::kTimeout:
      return "Timed out";
    case End::kError:
      return "Failed";
    case End::kRefused:
      return "Refused";
  }
  return "";
}

// Copy and Select All are about its words while it has the keyboard, not about
// the canvas's boxes: a read-only text does not say so by itself.
class LogText : public QPlainTextEdit {
 protected:
  bool event(QEvent* event) override {
    if (event->type() == QEvent::ShortcutOverride) {
      const auto* key = static_cast<QKeyEvent*>(event);
      if (key->matches(QKeySequence::Copy) ||
          key->matches(QKeySequence::SelectAll)) {
        event->accept();
        return true;
      }
    }
    return QPlainTextEdit::event(event);
  }
};

}  // namespace

LogPane::LogPane(QWidget* parent) : QWidget(parent), text_(new LogText) {
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  text_->setReadOnly(true);
  text_->setMaximumBlockCount(kMaxLines);
  text_->setFont(qtui::MonospaceFont());
  layout->addWidget(text_);
}

LogPane::~LogPane() = default;

void LogPane::Clear() { text_->clear(); }

void LogPane::Append(const std::string& line) {
  text_->appendPlainText(QString::fromStdString(line));
}

void LogPane::Finished(const engine::RunResult& result) {
  char seconds[32];
  std::snprintf(seconds, sizeof seconds, " after %.1f s", result.ms / 1000);
  std::string line = "— " + EndText(result.end) + seconds;
  if (!result.element.empty()) line += " · " + result.element;
  if (!result.message.empty()) line += ": " + result.message;
  Append(line);
}

std::string LogPane::text() const { return text_->toPlainText().toStdString(); }

}  // namespace gps::ui
