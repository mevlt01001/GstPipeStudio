// blockpalette.cc – see blockpalette.h.
// SPDX-License-Identifier: MIT
#include "ui/blocksview/blockpalette.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <QApplication>
#include <QByteArray>
#include <QColor>
#include <QDrag>
#include <QEvent>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMimeData>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPixmap>
#include <QPoint>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSize>
#include <QString>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>
#include <Qt>

#include "json/json.h"
#include "qtui/theme.h"
#include "ui/blocksview/blockart.h"

namespace gps::ui {
namespace {

QString Q(const std::string& text) { return QString::fromStdString(text); }

std::string Text(const json::Value& v, const char* key) {
  const json::Value* m = v.Find(key);
  return m == nullptr ? "" : m->text;
}

// One block of the palette.
class Piece : public QWidget {
 public:
  Piece(json::Value entry, BlockPalette* palette)
      : entry_(std::move(entry)), palette_(palette) {
    if (const json::Value* block = entry_.Find("block")) art_.LayOne(*block);
    setFixedSize(static_cast<int>(std::ceil(art_.size().width())) + 2,
                 static_cast<int>(std::ceil(art_.size().height())) + 2);
    setCursor(Qt::OpenHandCursor);
    setToolTip(Q(Text(entry_, "script")));
    setAccessibleName(Q(Text(entry_, "words")));
  }

 protected:
  // Its colours are in what was laid. Laid again here, not made anew by the
  // palette: Qt still walks the widgets there were.
  void changeEvent(QEvent* event) override {
    QWidget::changeEvent(event);
    const json::Value* block = entry_.Find("block");
    if (qtui::IsSchemeChange(*event) && block != nullptr) {
      art_.LayOne(*block);
    }
  }
  void paintEvent(QPaintEvent* /*event*/) override {
    QPainter painter(this);
    painter.translate(1, 1);
    art_.Paint(painter, 0, {});
  }
  void mousePressEvent(QMouseEvent* event) override { from_ = event->pos(); }
  void mouseMoveEvent(QMouseEvent* event) override {
    if (!from_ || (event->pos() - *from_).manhattanLength() <
                      QApplication::startDragDistance()) {
      return;
    }
    from_.reset();
    auto* data = new QMimeData;
    data->setData(
        BlockPalette::kEntry,
        QByteArray::fromStdString(json::Writer().value(entry_).str()));
    auto* drag = new QDrag(this);
    drag->setMimeData(data);
    drag->setPixmap(
        BlockPalette::PictureOf(*entry_.Find("block"), devicePixelRatioF()));
    drag->setHotSpot({12, 12});
    palette_->Hold(true);
    drag->exec(Qt::CopyAction);
    palette_->Hold(false);
  }
  void mouseDoubleClickEvent(QMouseEvent* /*event*/) override {
    emit palette_->Taken(json::Writer().value(entry_).str());
  }

 private:
  json::Value entry_;
  BlockPalette* palette_;
  BlockArt art_;
  std::optional<QPoint> from_;
};

}  // namespace

BlockPalette::BlockPalette(QWidget* parent)
    : QWidget(parent), families_(new QListWidget), pieces_(new QScrollArea) {
  setObjectName("Side");
  setAttribute(Qt::WA_StyledBackground);
  auto* layout = new QHBoxLayout(this);
  layout->setContentsMargins(6, 8, 0, 8);
  layout->setSpacing(6);
  families_->setFixedWidth(112);
  families_->setIconSize({10, 10});
  layout->addWidget(families_);
  pieces_->setWidgetResizable(true);
  layout->addWidget(pieces_, 1);
  connect(families_, &QListWidget::currentRowChanged, this, [this](int row) {
    if (row < 0) return;
    family_ = families_->item(row)->text().toStdString();
    Fill();
  });
}

BlockPalette::~BlockPalette() = default;

void BlockPalette::Show(const std::string& palette) {
  if (palette == text_) return;
  const bool first = text_.empty();
  text_ = palette;
  if (first) {
    Lay();
    return;
  }
  if (waiting_) return;
  waiting_ = true;
  if (!held_) QTimer::singleShot(0, this, &BlockPalette::Lay);
}

void BlockPalette::Hold(bool held) {
  held_ = held;
  if (!held_ && waiting_) QTimer::singleShot(0, this, &BlockPalette::Lay);
}

void BlockPalette::Lay() {
  if (held_) return;  // Hold asks again
  waiting_ = false;
  const int scrolled = pieces_->verticalScrollBar()->value();
  palette_ = json::Parse(text_).value_or(json::Value{});
  const std::string was = family_;
  std::vector<std::string> families;
  for (const json::Value& entry : palette_.items) {
    const std::string family = Text(entry, "family");
    // The hook itself is there already, and there is one.
    if (family != "Events" &&
        std::find(families.begin(), families.end(), family) == families.end()) {
      families.push_back(family);
    }
  }
  const QSignalBlocker quiet(families_);  // shown once, below
  families_->clear();
  for (const std::string& family : families) {
    QPixmap mark(10, 10);
    mark.fill(qtui::FamilyColor(family));
    QIcon icon(mark);
    icon.addPixmap(mark, QIcon::Selected);  // not tinted
    families_->addItem(new QListWidgetItem(icon, Q(family)));
  }
  ShowFamily(was);
  if (families_->currentRow() < 0) families_->setCurrentRow(0);
  if (const QListWidgetItem* item = families_->currentItem()) {
    family_ = item->text().toStdString();
    Fill();
  }
  if (family_ == was) {
    QTimer::singleShot(0, this, [this, scrolled] {  // once it is laid out
      pieces_->verticalScrollBar()->setValue(scrolled);
    });
  }
}

void BlockPalette::ShowFamily(const std::string& family) {
  for (int i = 0; i < families_->count(); ++i) {
    if (families_->item(i)->text().toStdString() == family) {
      families_->setCurrentRow(i);
    }
  }
}

int BlockPalette::shown() const {
  int count = 0;
  for (const json::Value& entry : palette_.items) {
    if (Text(entry, "family") == family_) ++count;
  }
  return count;
}

void BlockPalette::Fill() {
  auto* list = new QWidget;
  auto* layout = new QVBoxLayout(list);
  layout->setContentsMargins(4, 2, 10, 2);
  layout->setSpacing(3);
  bool told = false;  // what the family is about, once
  for (const json::Value& entry : palette_.items) {
    const json::Value* block = entry.Find("block");
    if (Text(entry, "family") != family_ || block == nullptr ||
        block->type != json::Value::Type::kObject) {
      continue;
    }
    const auto say = [&](const char* key, const char* name) {
      if (Text(entry, key).empty()) return;
      auto* words = new QLabel(Q(Text(entry, key)));
      words->setObjectName(name);
      words->setWordWrap(true);
      layout->addWidget(words);
    };
    if (!std::exchange(told, true)) {
      say("about", "FamilyAbout");
      layout->addSpacing(9);
    }
    layout->addWidget(new Piece(entry, this));
    say("words", "PieceWords");
    layout->addSpacing(9);
  }
  layout->addStretch();
  pieces_->setWidget(list);
  FitWords();
}

void BlockPalette::FitWords() {
  if (pieces_->widget() == nullptr) return;
  const int width = pieces_->viewport()->width() - 16;
  for (QLabel* words : pieces_->widget()->findChildren<QLabel*>()) {
    const int fits = std::max(width, 80);
    words->setMaximumWidth(fits);
    // The scroll area does not ask how high wrapped words are at this width.
    if (words->wordWrap()) words->setMinimumHeight(words->heightForWidth(fits));
  }
}

void BlockPalette::resizeEvent(QResizeEvent* event) {
  QWidget::resizeEvent(event);
  QTimer::singleShot(0, this,
                     &BlockPalette::FitWords);  // its parts have theirs
}

QPixmap BlockPalette::PictureOf(const json::Value& block, double ratio) {
  BlockArt art;
  art.LayOne(block);
  const QSize size(static_cast<int>(std::ceil(art.size().width())) + 2,
                   static_cast<int>(std::ceil(art.size().height())) + 2);
  QPixmap picture(size * ratio);
  picture.setDevicePixelRatio(ratio);
  picture.fill(Qt::transparent);
  QPainter painter(&picture);
  painter.setOpacity(0.85);
  painter.translate(1, 1);
  art.Paint(painter, 0, {});
  return picture;
}

}  // namespace gps::ui
