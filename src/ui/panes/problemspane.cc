// problemspane.cc – see problemspane.h.
// SPDX-License-Identifier: MIT
#include "ui/panes/problemspane.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLayoutItem>
#include <QMenu>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPushButton>
#include <QRectF>
#include <QScrollArea>
#include <QString>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>
#include <Qt>

#include "doc/problems/problems.h"
#include "doc/remedy/remedy.h"
#include "doc/standing/standing.h"
#include "qtui/icons.h"
#include "ui/look/look.h"

namespace gps::ui {
namespace {

QString Q(const std::string& text) { return QString::fromStdString(text); }

constexpr int kSign = 18;
constexpr int kSignLeft = 12;
constexpr int kTextLeft = 40;

QLabel* Words(const QString& text) {
  auto* words = new QLabel(text);
  words->setTextFormat(Qt::PlainText);
  words->setWordWrap(true);
  return words;
}

// One problem: its sign, where it is, under it what it is, and the ways out.
class Row : public QFrame {
 public:
  Row(ProblemsPane::Entry entry, std::function<void()> go)
      : entry_(std::move(entry)), go_(std::move(go)) {
    setObjectName("Problem");
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(kTextLeft, 7, 12, 8);
    row->setSpacing(12);
    auto* text = new QVBoxLayout;
    text->setSpacing(1);
    if (!entry_.where.empty()) {
      auto* name = Words(Q(entry_.where));
      name->setObjectName("SideTitle");
      text->addWidget(name);
      setCursor(Qt::PointingHandCursor);
      setFocusPolicy(Qt::TabFocus);
      setToolTip("Show where it is");
    }
    text->addWidget(Words(Q(entry_.text)));
    if (!entry_.more.empty()) {
      auto* more = Words(Q(entry_.more));
      more->setObjectName("Muted");
      text->addWidget(more);
    }
    row->addLayout(text, 1);
    for (const auto& [label, act] : entry_.ways) {
      auto* way = new QPushButton(Q(label));
      way->setCursor(Qt::ArrowCursor);
      connect(way, &QPushButton::clicked, this, [act = act, way] {
        // Later: what it does may take this row away.
        QTimer::singleShot(0, way->window(), act);
      });
      row->addWidget(way, 0, Qt::AlignVCenter);
    }
    setAccessibleName(All());
  }

 protected:
  void paintEvent(QPaintEvent* event) override {
    QFrame::paintEvent(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const auto look =
        LookOf(entry_.is_error ? doc::Tone::kError : doc::Tone::kWarning);
    if (look) {
      DrawIcon(p, look->icon, QRectF(kSignLeft, 7, kSign, kSign),
               qtui::ColorOf(look->ink));
    }
  }
  void mouseReleaseEvent(QMouseEvent* event) override {
    if (event->button() == Qt::LeftButton && rect().contains(event->pos())) {
      Go();
    }
  }
  void keyPressEvent(QKeyEvent* event) override {
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter ||
        event->key() == Qt::Key_Space) {
      Go();
    } else {
      QFrame::keyPressEvent(event);
    }
  }
  void contextMenuEvent(QContextMenuEvent* event) override {
    auto* menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->addAction("Copy the Text", this,
                    [this] { QApplication::clipboard()->setText(All()); });
    menu->popup(event->globalPos());
  }

 private:
  QString All() const {
    return Q((entry_.where.empty() ? "" : entry_.where + ": ") + entry_.text +
             (entry_.more.empty() ? "" : "\n" + entry_.more));
  }
  void Go() const {
    // It may be the end of this row: the check runs again.
    const std::function<void()> go = go_;
    if (!entry_.where.empty()) go();
  }

  ProblemsPane::Entry entry_;
  std::function<void()> go_;
};

// Under the problems: what is left when none of their ways out helped.
QWidget* AskingRow(const std::function<void()>& ask) {
  auto* all = new QWidget;
  auto* row = new QHBoxLayout(all);
  row->setContentsMargins(kTextLeft, 10, 12, 8);
  row->setSpacing(12);
  auto* text = Words("Still stuck? An AI helper can look at it with you.");
  text->setObjectName("Muted");
  row->addWidget(text, 1);
  auto* button = new QPushButton("Ask AI");
  button->setObjectName("AskAi");
  button->setToolTip(
      "Opens Claude with these problems written down. You read it before you "
      "send it");
  QObject::connect(button, &QPushButton::clicked, all, ask);
  row->addWidget(button, 0, Qt::AlignVCenter);
  return all;
}

}  // namespace

ProblemsPane::ProblemsPane(QWidget* parent)
    : QWidget(parent), none_(new QLabel), scroll_(new QScrollArea) {
  auto* list = new QWidget;
  rows_ = new QVBoxLayout(list);
  rows_->setContentsMargins(6, 6, 6, 6);
  rows_->setSpacing(0);
  rows_->addStretch(1);
  scroll_->setWidgetResizable(true);
  scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  scroll_->setWidget(list);
  none_->setObjectName("Hint");
  none_->setAlignment(Qt::AlignCenter);
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->addWidget(none_, 1);
  layout->addWidget(scroll_, 1);
  Show({}, "Not checked yet: press Check.");
}

ProblemsPane::~ProblemsPane() = default;

void ProblemsPane::Show(const std::vector<doc::Problem>& problems,
                        const std::string& otherwise) {
  std::vector<Entry> entries;
  entries.reserve(problems.size());
  for (const doc::Problem& p : problems) {
    Entry entry{p.is_error, p.element, p.text, p.more};
    if (p.remedy) {
      entry.ways.emplace_back(doc::WordThere(*p.remedy),
                              [this, r = *p.remedy] { emit RemedyWanted(r); });
    }
    if (!p.command.empty()) {
      entry.ways.emplace_back("Copy the Command", [this, command = p.command] {
        QApplication::clipboard()->setText(Q(command));
        emit Said("Copied: " + command + ". Paste it into a terminal");
      });
    }
    entries.push_back(std::move(entry));
  }
  List(std::move(entries), otherwise);
}

void ProblemsPane::List(std::vector<Entry> entries,
                        const std::string& otherwise) {
  entries_ = std::move(entries);
  while (rows_->count() > 1) {  // not the room below them
    QLayoutItem* item = rows_->takeAt(0);
    item->widget()->hide();
    item->widget()->deleteLater();  // it may be a press on it that led here
    delete item;
  }
  for (std::size_t i = 0; i < entries_.size(); ++i) {
    const auto go = [this, i] {
      if (i >= entries_.size()) return;
      const std::string where = entries_[i].where;
      emit Clicked(static_cast<int>(i));
      emit ElementClicked(where);
    };
    rows_->insertWidget(rows_->count() - 1, new Row(entries_[i], go));
  }
  if (asking_ && std::ranges::any_of(entries_, &Entry::is_error)) {
    rows_->insertWidget(rows_->count() - 1,
                        AskingRow([this] { emit AskWanted(); }));
  }
  none_->setText(Q(otherwise));
  none_->setVisible(entries_.empty());
  scroll_->setVisible(!entries_.empty());
}

}  // namespace gps::ui
