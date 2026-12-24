// palette.cc – see palette.h.
// SPDX-License-Identifier: MIT
#include "ui/palette/palette.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include <QApplication>
#include <QEvent>
#include <QFrame>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QLocale>
#include <QString>
#include <QVBoxLayout>
#include <QVariant>
#include <QWidget>
#include <Qt>

#include "model/stock/stock.h"
#include "qtui/rows.h"
#include "qtui/searchfield.h"
#include "search/search.h"
#include "ui/look/look.h"

namespace gps::ui {
namespace {

constexpr int kWidth = 560;
constexpr int kTop = 56;    // under the top bar
constexpr int kShown = 10;  // rows before it scrolls
constexpr int kMost = 100;  // rows; who wants another types on

QString Q(const std::string& text) { return QString::fromStdString(text); }

}  // namespace

PaletteEntry EntryOf(const model::StockItem& item, std::function<void()> run,
                     const QString& why_off) {
  const Look look = LookOf(item.kind);
  return {.text = Q(item.name),
          .words = Q(item.words),
          .why_off = why_off,
          .run = std::move(run),
          .icon = look.icon,
          .ink = look.ink,
          .typed = Q(item.typed + " " + item.more),
          .everyday = item.everyday,
          .nvidia = item.nvidia};
}

CommandPalette::CommandPalette(QWidget* parent)
    : QFrame(parent),
      search_(new qtui::SearchField("")),
      list_(new QListWidget) {
  setObjectName("Palette");
  setFrameShape(QFrame::NoFrame);
  hide();
  search_->Line().installEventFilter(this);
  list_->setFocusPolicy(Qt::NoFocus);
  qtui::UseRows(*list_);
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 8);
  layout->setSpacing(6);
  auto* top = new QVBoxLayout;
  top->setContentsMargins(10, 10, 10, 0);
  top->addWidget(search_);
  layout->addLayout(top);
  layout->addWidget(list_);
  connect(&search_->Line(), &QLineEdit::textChanged, this,
          [this] { Filter(); });
  connect(list_, &QListWidget::itemClicked, this,
          [this](QListWidgetItem* item) { Run(list_->row(item)); });
  parent->installEventFilter(this);  // a click away, a resize
}

CommandPalette::~CommandPalette() = default;

QLineEdit& CommandPalette::SearchField() const { return search_->Line(); }

void CommandPalette::Open(std::vector<PaletteEntry> entries,
                          const QString& asks) {
  if (isHidden()) before_ = QApplication::focusWidget();
  search_->Line().setPlaceholderText(asks);
  entries_ = std::move(entries);
  search_->Line().clear();
  QWidget* over = parentWidget();
  setFixedWidth(std::min(kWidth, over->width() - 32));
  Filter();
  move((over->width() - width()) / 2, kTop);
  show();
  raise();
  search_->Line().setFocus();
}

bool CommandPalette::eventFilter(QObject* watched, QEvent* event) {
  if (watched == &search_->Line() && event->type() == QEvent::KeyPress) {
    switch (static_cast<QKeyEvent*>(event)->key()) {
      case Qt::Key_Escape:
        Leave();
        return true;
      case Qt::Key_Down:
        Step(+1);
        return true;
      case Qt::Key_Up:
        Step(-1);
        return true;
      case Qt::Key_Return:
      case Qt::Key_Enter:
        Run(list_->currentRow());
        return true;
      default:
        break;
    }
  }
  if (watched == parentWidget() && isVisible() &&
      (event->type() == QEvent::MouseButtonPress ||
       event->type() == QEvent::Resize)) {
    hide();  // a click on the window, not on the palette
  }
  return QFrame::eventFilter(watched, event);
}

void CommandPalette::Filter() {
  const search::Typed typed(search_->Line().text().toStdString());
  std::vector<std::pair<int, std::size_t>> picked;  // the rank, the entry
  for (std::size_t i = 0; i < entries_.size(); ++i) {
    const PaletteEntry& e = entries_[i];
    const std::string name = e.text.toStdString();
    const std::string words = e.words.toStdString();
    const std::string about = e.typed.toStdString();
    if (const auto rank = typed.Rank({name, words, about, e.everyday})) {
      picked.emplace_back(*rank, i);
    }
  }
  std::ranges::stable_sort(picked, {}, &std::pair<int, std::size_t>::first);
  found_ = static_cast<int>(picked.size());

  list_->clear();
  for (const auto& [rank, index] : picked) {
    if (list_->count() == kMost) break;
    const PaletteEntry& e = entries_[index];
    const bool on = e.why_off.isEmpty();
    auto* item = qtui::MakeRow(
        {e.text, on ? e.words : e.why_off, e.icon, e.ink, e.nvidia, e.keys});
    item->setData(Qt::UserRole, static_cast<int>(index));
    if (!on) item->setFlags(item->flags() & ~Qt::ItemIsEnabled);
    list_->addItem(item);  // the list owns it
  }
  if (found_ == 0 || found_ > kMost) {
    auto* note = qtui::MakeRow(
        found_ == 0
            ? qtui::RowText{"Nothing like that", "Try another word"}
            : qtui::RowText{
                  QLocale(QLocale::English).toString(found_ - kMost) + " more",
                  "Type to find them"});
    note->setFlags(Qt::NoItemFlags);
    list_->addItem(note);
  }
  const int rows = std::clamp(list_->count(), 1, kShown);
  list_->setFixedHeight(rows * list_->sizeHintForRow(0));
  adjustSize();
  list_->setCurrentRow(-1);
  Step(+1);
}

void CommandPalette::Step(int by) {
  for (int row = list_->currentRow() + by; row >= 0 && row < list_->count();
       row += by) {
    if (!list_->item(row)->flags().testFlag(Qt::ItemIsEnabled)) continue;
    list_->setCurrentRow(row);
    return;
  }
}

void CommandPalette::Leave() {
  hide();
  if (before_ != nullptr) before_->setFocus();
}

void CommandPalette::Run(int row) {
  const QListWidgetItem* item = list_->item(row);
  if (item == nullptr || !item->flags().testFlag(Qt::ItemIsEnabled)) return;
  const PaletteEntry& e =
      entries_[static_cast<std::size_t>(item->data(Qt::UserRole).toInt())];
  const std::function<void()> run = e.run;  // the entries may go with it
  Leave();
  if (run) run();
}

}  // namespace gps::ui
