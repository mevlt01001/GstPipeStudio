// activity.cc – see activity.h.
// SPDX-License-Identifier: MIT
#include "ui/activity/activity.h"

#include <functional>
#include <utility>
#include <vector>

#include <QDateTime>
#include <QHideEvent>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QShowEvent>
#include <QString>
#include <QVBoxLayout>
#include <QWidget>
#include <Qt>

#include "ai/audit/audit.h"
#include "qtui/icons.h"
#include "qtui/rows.h"
#include "qtui/words.h"

namespace gps::ui {
namespace {

constexpr int kAgainMs = 2000;

// "added queue_1" -> "Added queue_1".
QString Sentence(const QString& told) {
  return told.left(1).toUpper() + told.mid(1);
}

QListWidgetItem* RowOf(const ai::Done& done, const QDateTime& now) {
  const QString when =
      qtui::WhenText(QDateTime::fromSecsSinceEpoch(done.at), now);
  const QString who = done.who.empty() ? "An AI client" : qtui::Q(done.who);
  const QString what = Sentence(qtui::Q(done.told));
  auto* item = qtui::MakeRow(
      {.first = what,
       .second = when + " · " + who,
       .icon = done.ok ? qtui::Icon::kCheck : qtui::Icon::kProblem,
       .ink = done.ok ? qtui::Ink::kMuted : qtui::Ink::kError});
  item->setToolTip(what + "\n" + who + ", " + when +
                   (done.in_window ? "\nIn this window" : "\nIn a file"));
  return item;
}

}  // namespace

ActivityPane::ActivityPane(std::function<std::vector<ai::Done>()> read,
                           QWidget* parent)
    : QWidget(parent),
      read_(std::move(read)),
      note_(new QLabel),
      list_(new QListWidget) {
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(8);
  note_->setObjectName("Muted");
  note_->setWordWrap(true);
  note_->setContentsMargins(14, 0, 14, 0);
  layout->addWidget(note_);
  layout->addWidget(list_, 1);
  qtui::UseRows(*list_);
  again_.setInterval(kAgainMs);
  connect(&again_, &QTimer::timeout, this, [this] { Look(); });
}

ActivityPane::~ActivityPane() = default;

void ActivityPane::showEvent(QShowEvent* event) {
  QWidget::showEvent(event);
  Look();
  again_.start();
}

void ActivityPane::hideEvent(QHideEvent* event) {
  QWidget::hideEvent(event);
  again_.stop();
}

void ActivityPane::Look() {
  std::vector<ai::Done> last = read_();
  if (looked_ && last == shown_) return;  // where one reads stays where it is
  looked_ = true;
  shown_ = std::move(last);
  list_->clear();
  const QDateTime now = QDateTime::currentDateTime();
  for (const ai::Done& done : shown_) list_->addItem(RowOf(done, now));
  const bool any = !shown_.empty();
  note_->setText(any ? "What AI helpers did, the newest first. In this window "
                       "Ctrl+Z takes a change back."
                     : "No AI helper has done anything here yet. Connect one "
                       "in Edit > Settings, then ask it for a pipeline.");
  list_->setVisible(any);
  static_cast<QVBoxLayout*>(layout())->setAlignment(
      note_, any ? Qt::Alignment() : Qt::AlignTop);
}

}  // namespace gps::ui
