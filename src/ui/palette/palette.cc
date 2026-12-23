// palette.cc – see palette.h.
// SPDX-License-Identifier: MIT
#include "ui/palette/palette.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <utility>
#include <vector>

#include <QEvent>
#include <QFrame>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QSize>
#include <QString>
#include <QVBoxLayout>
#include <QVariant>
#include <QWidget>
#include <Qt>

namespace gps::ui {
namespace {

constexpr int kWidth = 560;
constexpr int kTop = 56;    // under the top bar
constexpr int kShown = 12;  // rows before it scrolls
constexpr int kRow = 30;

}  // namespace

int Match(const QString& typed, const QString& text) {
  const QString t = typed.trimmed().toLower();
  const QString s = text.toLower();
  if (t.isEmpty()) return 1;
  if (s == t) return 5;
  if (s.startsWith(t)) return 4;
  const qsizetype at = s.indexOf(t);
  if (at > 0) {
    const QChar before = s[at - 1];
    return before.isLetterOrNumber() ? 2 : 3;  // inside, or a word's start
  }
  qsizetype from = 0;  // its letters in order
  for (const QChar c : t) {
    if (c.isSpace()) continue;
    from = s.indexOf(c, from);
    if (from < 0) return 0;
    ++from;
  }
  return 1;
}

namespace {

// What an entry is counts too, behind the names.
int ScoreOf(const QString& typed, const PaletteEntry& e) {
  const int score = Match(typed, e.text);
  return score < 2 && Match(typed, e.detail) >= 2 ? 2 : score;
}

}  // namespace

CommandPalette::CommandPalette(QWidget* parent)
    : QFrame(parent), search_(new QLineEdit), list_(new QListWidget) {
  setObjectName("Palette");
  setFrameShape(QFrame::NoFrame);
  hide();
  search_->setClearButtonEnabled(true);
  search_->installEventFilter(this);
  list_->setFocusPolicy(Qt::NoFocus);
  list_->setUniformItemSizes(true);
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(8, 8, 8, 8);
  layout->setSpacing(6);
  layout->addWidget(search_);
  layout->addWidget(list_);
  connect(search_, &QLineEdit::textChanged, this, [this] { Filter(); });
  connect(list_, &QListWidget::itemClicked, this,
          [this](QListWidgetItem* item) { Run(list_->row(item)); });
  parent->installEventFilter(this);  // a click away, a resize
}

CommandPalette::~CommandPalette() = default;

void CommandPalette::Open(std::vector<PaletteEntry> entries,
                          const QString& asks) {
  search_->setPlaceholderText(asks);
  entries_ = std::move(entries);
  search_->clear();
  Filter();
  QWidget* over = parentWidget();
  setFixedWidth(std::min(kWidth, over->width() - 32));
  move((over->width() - width()) / 2, kTop);
  show();
  raise();
  search_->setFocus();
}

int CommandPalette::shown() const {
  return static_cast<int>(
      std::ranges::count_if(entries_, [this](const PaletteEntry& e) {
        return ScoreOf(search_->text(), e) > 0;
      }));
}

bool CommandPalette::eventFilter(QObject* watched, QEvent* event) {
  if (watched == search_ && event->type() == QEvent::KeyPress) {
    const auto* key = static_cast<QKeyEvent*>(event);
    const int row = list_->currentRow();
    switch (key->key()) {
      case Qt::Key_Escape:
        hide();
        return true;
      case Qt::Key_Down:
        list_->setCurrentRow(std::min(row + 1, list_->count() - 1));
        return true;
      case Qt::Key_Up:
        list_->setCurrentRow(std::max(row - 1, 0));
        return true;
      case Qt::Key_Return:
      case Qt::Key_Enter:
        Run(row);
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
  struct Scored {
    int score;
    int index;
  };
  std::vector<Scored> picked;
  for (int i = 0; i < static_cast<int>(entries_.size()); ++i) {
    const PaletteEntry& e = entries_[static_cast<std::size_t>(i)];
    if (const int score = ScoreOf(search_->text(), e)) {
      picked.push_back({score, i});
    }
  }
  std::stable_sort(picked.begin(), picked.end(),
                   [](const Scored& a, const Scored& b) {
                     return a.score > b.score;  // the given order otherwise
                   });
  list_->clear();
  for (const Scored& p : picked) {
    const PaletteEntry& e = entries_[static_cast<std::size_t>(p.index)];
    QString line = e.text + "    " + e.detail;
    if (!e.keys.isEmpty()) line += "    " + e.keys;
    auto* item = new QListWidgetItem(line);
    item->setData(Qt::UserRole, p.index);
    item->setSizeHint(QSize(0, kRow));
    if (!e.why_off.isEmpty()) {
      item->setFlags(item->flags() & ~Qt::ItemIsEnabled);
      item->setToolTip(e.why_off);
    }
    list_->addItem(item);  // the list owns it
  }
  if (list_->count() == 0) {
    auto* none = new QListWidgetItem("Nothing matches: try another word");
    none->setFlags(Qt::NoItemFlags);
    list_->addItem(none);
  }
  // As tall as its rows, up to kShown.
  const int rows = std::clamp(list_->count(), 1, kShown);
  list_->setFixedHeight(rows * kRow + 4);
  adjustSize();
  for (int row = 0; row < list_->count(); ++row) {  // the first that runs
    if (list_->item(row)->flags() & Qt::ItemIsEnabled) {
      list_->setCurrentRow(row);
      break;
    }
  }
}

void CommandPalette::Run(int row) {
  QListWidgetItem* item = list_->item(row);
  if (!item || !(item->flags() & Qt::ItemIsEnabled)) return;
  const PaletteEntry& e =
      entries_[static_cast<std::size_t>(item->data(Qt::UserRole).toInt())];
  const std::function<void()> run = e.run;  // the entries may go with it
  hide();
  if (run) run();
}

}  // namespace gps::ui
