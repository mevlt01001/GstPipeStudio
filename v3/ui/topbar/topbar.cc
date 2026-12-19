// topbar.cc – see topbar.h.
// SPDX-License-Identifier: MIT
#include "ui/topbar/topbar.h"

#include <QAction>
#include <QColor>
#include <QEvent>
#include <QFont>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QMenuBar>
#include <QPalette>
#include <QString>
#include <QToolButton>
#include <QWidget>
#include <Qt>

#include "commands/commands.h"
#include "qtui/theme.h"

namespace gps::ui {
namespace {

QToolButton* Button(QAction* action, const char* name) {
  auto* button = new QToolButton;
  button->setDefaultAction(action);
  button->setObjectName(name);  // its look: qtui's style sheet
  button->setToolButtonStyle(Qt::ToolButtonTextOnly);
  button->setCursor(Qt::PointingHandCursor);
  return button;
}

}  // namespace

TopBar::TopBar(QMenuBar* menus, QAction* search, QAction* validate,
               QAction* stop, QAction* run, QWidget* parent)
    : QWidget(parent), word_(new QLabel) {
  setObjectName("TopBar");
  setAttribute(Qt::WA_StyledBackground);
  setFixedHeight(48);
  auto* brand = new QLabel("GstPipeStudio");
  brand->setObjectName("Brand");
  QFont bold = qtui::UiFont(11);
  bold.setBold(true);
  brand->setFont(bold);
  menus->setNativeMenuBar(false);  // in the bar, not the desktop's
  auto* layout = new QHBoxLayout(this);
  layout->setContentsMargins(12, 0, 12, 0);
  layout->setSpacing(8);
  layout->addWidget(brand);
  layout->addWidget(menus, 0, Qt::AlignVCenter);
  layout->addStretch(1);
  auto* find = new QToolButton;  // looks like a field; opens the palette
  find->setObjectName("Search");
  find->setText("Search commands and elements      " +
                search->shortcut().toString(QKeySequence::NativeText));
  find->setToolTip(search->text().remove('&'));
  find->setCursor(Qt::PointingHandCursor);
  connect(find, &QToolButton::clicked, search, &QAction::trigger);
  layout->addWidget(find);
  layout->addStretch(1);
  layout->addWidget(word_);
  layout->addSpacing(4);
  layout->addWidget(Button(validate, "Validate"));
  layout->addWidget(Button(stop, "Stop"));
  layout->addWidget(Button(run, "Run"));
  Color();
}

TopBar::~TopBar() = default;

void TopBar::ShowState(const commands::State& state, int elements) {
  using commands::Verdict;
  QString word;
  if (state.running) {
    word = "● Running";
    tone_ = Tone::kLive;
  } else if (state.validating) {
    word = "Validating…";
    tone_ = Tone::kMuted;
  } else if (state.empty) {
    tone_ = Tone::kMuted;  // nothing to say of nothing
  } else if (state.verdict == Verdict::kReady) {
    word = QString("✓ Valid · %1 element%2")
               .arg(elements)
               .arg(elements == 1 ? "" : "s");
    tone_ = Tone::kLive;
  } else if (state.verdict == Verdict::kIncomplete) {
    word = "Not complete";
    tone_ = Tone::kWarning;
  } else if (state.verdict == Verdict::kProblem) {
    word = "Problems";
    tone_ = Tone::kError;
  } else {
    word = "Not validated";
    tone_ = Tone::kMuted;
  }
  word_->setText(word);
  Color();
}

QString TopBar::Word() const { return word_->text(); }

void TopBar::changeEvent(QEvent* event) {
  QWidget::changeEvent(event);
  if (qtui::IsSchemeChange(*event)) Color();
}

void TopBar::Color() {
  const qtui::Colors& c = qtui::Current();
  const QColor tone = tone_ == Tone::kLive      ? c.live
                      : tone_ == Tone::kWarning ? c.warning
                      : tone_ == Tone::kError   ? c.error
                                                : c.muted;
  QPalette palette = word_->palette();
  palette.setColor(QPalette::WindowText, tone);
  word_->setPalette(palette);
}

}  // namespace gps::ui
