// findbar.cc – see findbar.h.
// SPDX-License-Identifier: MIT
#include "ui/findbar/findbar.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QObject>
#include <QString>
#include <QToolButton>
#include <QWidget>
#include <Qt>

#include "doc/lookup/lookup.h"
#include "model/graph/graph.h"
#include "qtui/icons.h"
#include "qtui/searchfield.h"
#include "ui/canvas/canvas.h"
#include "ui/drawing/drawing.h"

namespace gps::ui {
namespace {

constexpr int kWidth = 340;
constexpr int kCountWidth = 58;  // "12 of 24"

}  // namespace

FindBar::FindBar(CanvasView* canvas, std::function<const model::Graph&()> graph,
                 QWidget* parent)
    : QFrame(parent),
      canvas_(canvas),
      graph_(std::move(graph)),
      field_(new qtui::SearchField("Name, element or value")),
      count_(new QLabel),
      before_(new QToolButton),
      next_(new QToolButton) {
  setObjectName("Find");
  setFixedWidth(kWidth);
  count_->setObjectName("Hint");
  count_->setMinimumWidth(kCountWidth);
  count_->setAlignment(Qt::AlignCenter);
  auto* close = new QToolButton;
  const auto dress = [](QToolButton* button, qtui::Icon icon, const char* tip) {
    button->setIcon(qtui::IconOf(icon, qtui::Ink::kMuted));
    button->setToolTip(tip);
    button->setAccessibleName(tip);
    button->setFocusPolicy(Qt::NoFocus);
  };
  dress(before_, qtui::Icon::kUp, "The one before (Shift+Enter)");
  dress(next_, qtui::Icon::kDown, "The next (Enter)");
  dress(close, qtui::Icon::kClose, "Close (Esc)");
  auto* row = new QHBoxLayout(this);
  row->setContentsMargins(6, 5, 4, 5);
  row->setSpacing(2);
  row->addWidget(field_, 1);
  row->addWidget(count_);
  for (QToolButton* button : {before_, next_, close}) row->addWidget(button);
  field_->Line().installEventFilter(this);
  connect(&field_->Line(), &QLineEdit::textChanged, this, [this] { Look(); });
  connect(before_, &QToolButton::clicked, this, [this] { Turn(-1); });
  connect(next_, &QToolButton::clicked, this, [this] { Turn(+1); });
  connect(close, &QToolButton::clicked, this, [this] { Close(); });
  Tell();
  hide();
}

void FindBar::Open() {
  show();
  raise();
  field_->Line().setFocus();
  field_->Line().selectAll();
  Look();
}

void FindBar::Close() {
  if (isHidden()) return;
  hide();
  canvas_->Light(std::nullopt);
  canvas_->setFocus();
  emit Closed();
}

void FindBar::Again() {
  if (!isHidden()) Look();
}

void FindBar::Look() {
  const std::string typed = field_->Line().text().trimmed().toStdString();
  found_ = doc::LookUp(graph_(), typed);
  // Where the user is already, if that is one of them.
  const auto* chosen = std::get_if<std::string>(&canvas_->selection());
  const auto it = chosen ? std::ranges::find(found_, *chosen) : found_.end();
  at_ = it == found_.end() ? -1 : static_cast<int>(it - found_.begin());
  canvas_->Light(typed.empty()
                     ? std::nullopt
                     : std::optional(Boxes(found_.begin(), found_.end())));
  if (at_ < 0 && !found_.empty()) canvas_->Reveal(found_.front());
  Tell();
}

void FindBar::Tell() {
  const auto all = static_cast<int>(found_.size());
  count_->setText(field_->Line().text().trimmed().isEmpty() ? QString()
                  : all == 0                                ? "none"
                  : at_ < 0 ? QString("%1 found").arg(all)
                            : QString("%1 of %2").arg(at_ + 1).arg(all));
  before_->setEnabled(all > 0);
  next_->setEnabled(all > 0);
}

void FindBar::Turn(int by) {
  if (found_.empty()) return;
  const auto all = static_cast<int>(found_.size());
  at_ = at_ < 0 ? (by > 0 ? 0 : all - 1) : (at_ + by + all) % all;
  canvas_->Select(found_[static_cast<std::size_t>(at_)]);
  Tell();
  emit Turned();
}

bool FindBar::eventFilter(QObject* watched, QEvent* event) {
  const bool over = event->type() == QEvent::ShortcutOverride;
  if (!over && event->type() != QEvent::KeyPress) {
    return QFrame::eventFilter(watched, event);
  }
  const auto* key = static_cast<QKeyEvent*>(event);
  const bool enter =
      key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter;
  if (!enter && key->key() != Qt::Key_Escape) {
    return QFrame::eventFilter(watched, event);
  }
  event->accept();  // not the window's, which would stop or close something
  if (over) return true;
  if (enter) {
    Turn(key->modifiers() & Qt::ShiftModifier ? -1 : +1);
  } else {
    Close();
  }
  return true;
}

}  // namespace gps::ui
