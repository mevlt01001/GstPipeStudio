// topbar.cc – see topbar.h.
// SPDX-License-Identifier: MIT
#include "ui/topbar/topbar.h"

#include <utility>

#include <QAction>
#include <QColor>
#include <QEvent>
#include <QFont>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPalette>
#include <QResizeEvent>
#include <QSizePolicy>
#include <QString>
#include <QToolButton>
#include <QWidget>
#include <Qt>

#include "commands/commands.h"
#include "qtui/frame.h"
#include "qtui/theme.h"

namespace gps::ui {
namespace {

// Below these widths the bar leaves a part out; Run never goes off the side.
constexpr int kBrandFrom = 1300;
constexpr int kWordFrom = 920;
constexpr int kSearchTextFrom = 1240;

QToolButton* Button(QAction* action, const char* name) {
  auto* button = new QToolButton;
  button->setDefaultAction(action);
  button->setObjectName(name);  // its look: qtui's style sheet
  button->setToolButtonStyle(Qt::ToolButtonTextOnly);
  button->setCursor(Qt::PointingHandCursor);
  return button;
}

}  // namespace

TopBar::TopBar(QMenuBar* menus, const Actions& actions, QWidget* parent)
    : QWidget(parent),
      brand_(new QLabel("GstPipeStudio")),
      word_(new QLabel),
      search_(new QToolButton),
      maximize_(new QToolButton),
      search_text_(
          "Search commands and elements      " +
          actions.search->shortcut().toString(QKeySequence::NativeText)) {
  setObjectName("TopBar");
  setAttribute(Qt::WA_StyledBackground);
  setFixedHeight(48);
  brand_->setObjectName("Brand");
  QFont bold = qtui::UiFont(11);
  bold.setBold(true);
  brand_->setFont(bold);
  menus->setNativeMenuBar(false);  // in the bar, not the desktop's
  menus->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
  search_->setObjectName("Search");  // looks like a field; opens the palette
  search_->setText(search_text_);
  search_->setToolTip(actions.search->text().remove('&'));
  search_->setCursor(Qt::PointingHandCursor);
  search_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
  connect(search_, &QToolButton::clicked, actions.search, &QAction::trigger);
  auto* layout = new QHBoxLayout(this);
  layout->setContentsMargins(12, 0, 6, 0);
  layout->setSpacing(8);
  layout->addWidget(brand_);
  layout->addWidget(menus, 0, Qt::AlignVCenter);
  for (const auto& [action, sign] :
       {std::pair{actions.undo, "↶"}, {actions.redo, "↷"}}) {
    auto* b = new QToolButton;
    b->setObjectName("HistoryButton");
    b->setAccessibleName(action->text().remove('&'));
    b->setText(sign);
    b->setFocusPolicy(Qt::NoFocus);
    const auto follow = [b, a = action] {
      b->setEnabled(a->isEnabled());
      b->setToolTip(a->toolTip());
    };
    connect(b, &QToolButton::clicked, action, &QAction::trigger);
    connect(action, &QAction::changed, b, follow);
    follow();
    layout->addWidget(b);
  }
  layout->addStretch(1);
  layout->addWidget(search_);
  layout->addStretch(1);
  layout->addWidget(word_);
  layout->addSpacing(4);
  layout->addWidget(Button(actions.validate, "Validate"));
  layout->addWidget(Button(actions.stop, "Stop"));
  layout->addWidget(Button(actions.run, "Run"));
  layout->addSpacing(8);
  // The window's own: it has no title bar of the desktop's.
  const auto own = [this, layout](const char* text, const char* name,
                                  const char* tip, auto what) {
    auto* b = new QToolButton;
    b->setText(text);
    b->setObjectName(name);
    b->setToolTip(tip);
    b->setFocusPolicy(Qt::NoFocus);
    connect(b, &QToolButton::clicked, this, what);
    layout->addWidget(b);
    return b;
  };
  own("—", "WindowButton", "Minimize", [this] { window()->showMinimized(); });
  maximize_ = own("□", "WindowButton", "Maximize",
                  [this] { qtui::ToggleMaximized(this); });
  own("✕", "WindowClose", "Close", [this] { window()->close(); });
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
  word_->setToolTip(
      QString::fromStdString(commands::WhyOff(commands::Command::kRun, state)));
  Color();
}

QString TopBar::Word() const { return word_->text(); }

void TopBar::mousePressEvent(QMouseEvent* event) {
  if (event->button() == Qt::LeftButton) qtui::MoveWindow(this);
  QWidget::mousePressEvent(event);
}

void TopBar::mouseDoubleClickEvent(QMouseEvent* event) {
  if (event->button() == Qt::LeftButton) qtui::ToggleMaximized(this);
  QWidget::mouseDoubleClickEvent(event);
}

void TopBar::resizeEvent(QResizeEvent* event) {
  QWidget::resizeEvent(event);
  Fit();
}

bool TopBar::eventFilter(QObject* watched, QEvent* event) {
  if (watched == window() && event->type() == QEvent::WindowStateChange) {
    const bool big = window()->isMaximized();
    maximize_->setText(big ? "❐" : "□");
    maximize_->setToolTip(big ? "Restore" : "Maximize");
  }
  return QWidget::eventFilter(watched, event);
}

void TopBar::Fit() {
  const int w = width();
  brand_->setVisible(w >= kBrandFrom);
  word_->setVisible(w >= kWordFrom);
  search_->setText(w >= kSearchTextFrom ? search_text_ : "Search…");
}

void TopBar::changeEvent(QEvent* event) {
  QWidget::changeEvent(event);
  if (event->type() == QEvent::ParentChange && window() != this) {
    window()->installEventFilter(this);  // its maximized state
  }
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
