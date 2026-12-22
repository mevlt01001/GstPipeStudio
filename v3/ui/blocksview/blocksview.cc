// blocksview.cc – see blocksview.h.
// SPDX-License-Identifier: MIT
#include "ui/blocksview/blocksview.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <optional>
#include <set>
#include <string>
#include <utility>

#include <QAction>
#include <QApplication>
#include <QByteArray>
#include <QContextMenuEvent>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFont>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QObject>
#include <QPaintEvent>
#include <QPainter>
#include <QPen>
#include <QPlainTextEdit>
#include <QPoint>
#include <QPointF>
#include <QRect>
#include <QRectF>
#include <QSize>
#include <QString>
#include <QWidget>
#include <Qt>

#include "forge/blocks/edit.h"
#include "json/json.h"
#include "qtui/theme.h"
#include "ui/blocksview/blockart.h"
#include "ui/blocksview/blockpalette.h"

namespace gps::ui {
namespace {

constexpr int kMargin = 28;
constexpr const char* kMoved = "application/x-gps-moved-block";  // a pointer

QString Q(const std::string& text) { return QString::fromStdString(text); }

std::string Held(const QMimeData& data, const char* format) {
  return data.data(format).toStdString();
}

// The editor over a C++ block: written when it is left, not on Escape.
class LinesEdit : public QPlainTextEdit {
 public:
  using QPlainTextEdit::QPlainTextEdit;
  bool dropped() const { return dropped_; }

 protected:
  void keyPressEvent(QKeyEvent* event) override {
    if (event->key() == Qt::Key_Escape) {
      dropped_ = true;
      clearFocus();
      return;
    }
    QPlainTextEdit::keyPressEvent(event);
  }

 private:
  bool dropped_ = false;
};

// Calls done once, when the editor loses the focus.
class WhenLeft : public QObject {
 public:
  WhenLeft(QObject* parent, std::function<void()> done)
      : QObject(parent), done_(std::move(done)) {}

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override {
    if (event->type() == QEvent::FocusOut && done_) {
      std::exchange(done_, nullptr)();
    }
    return QObject::eventFilter(watched, event);
  }

 private:
  std::function<void()> done_;
};

}  // namespace

BlocksView::BlocksView(QWidget* parent) : QWidget(parent) {
  setAcceptDrops(true);
  setFocusPolicy(Qt::StrongFocus);
}

BlocksView::~BlocksView() = default;

void BlocksView::Show(const std::string& blocks) {
  if (blocks == blocks_) return;
  blocks_ = blocks;
  Lay();
}

void BlocksView::Lay() {
  const auto all = json::Parse(blocks_);
  art_.LayBlocks(all ? *all : json::Value{});
  target_.reset();
  setMinimumSize(sizeHint());
  updateGeometry();
  update();
}

void BlocksView::Choose(int line) {
  chosen_ = line;
  update();
}

void BlocksView::SetBad(const std::set<int>& lines) {
  bad_ = lines;
  update();
}

template <class Answer>
void BlocksView::Tell(const Answer& answer) {
  if (answer.why.empty()) {
    emit Changed(answer.script);
  } else {
    emit Refused(answer.why);
  }
}

void BlocksView::Add(const std::string& entry) {
  std::string body;                             // the hook's
  int index = std::numeric_limits<int>::max();  // the end
  const BlockArt::Head* head = Chosen();
  const auto all = json::Parse(blocks_);
  if (head != nullptr && head->top) {  // in it, when it holds blocks
    if (all && json::At(*all, head->pointer + "/body") != nullptr) {
      body = head->pointer + "/body";
    }
  } else if (head != nullptr) {
    const size_t slash = head->pointer.rfind('/');
    body = head->pointer.substr(0, slash);
    index = std::stoi(head->pointer.substr(slash + 1)) + 1;
  }
  Tell(forge::PutWord(blocks_, body, index, entry));
}

void BlocksView::TakeChosen() {
  const BlockArt::Head* head = Chosen();
  if (head != nullptr && !head->hat) {
    Tell(forge::TakeBlock(blocks_, head->pointer));
  }
}

std::optional<QRectF> BlocksView::RectOf(const std::string& pointer) const {
  for (const BlockArt::Head& h : art_.heads()) {
    if (h.pointer == pointer) return h.rect.translated(kMargin, kMargin);
  }
  for (const BlockArt::Slot& s : art_.values()) {
    if (s.pointer == pointer) return s.rect.translated(kMargin, kMargin);
  }
  return std::nullopt;
}

QSize BlocksView::sizeHint() const {
  return {static_cast<int>(std::ceil(art_.size().width())) + 2 * kMargin,
          static_cast<int>(std::ceil(art_.size().height())) + 2 * kMargin};
}

const BlockArt::Head* BlocksView::HeadAt(QPointF at) const {
  for (const BlockArt::Head& h : art_.heads()) {
    if (h.rect.contains(at)) return &h;
  }
  return nullptr;
}

const BlockArt::Slot* BlocksView::SlotAt(QPointF at) const {
  const BlockArt::Slot* found = nullptr;
  for (const BlockArt::Slot& s : art_.values()) {
    if (s.rect.contains(at)) found = &s;  // what a slot holds comes after it
  }
  return found;
}

const BlockArt::Head* BlocksView::Chosen() const {
  for (const BlockArt::Head& h : art_.heads()) {
    if (chosen_ > 0 && h.line == chosen_) return &h;
  }
  return nullptr;
}

// ---- the mouse and the keys

void BlocksView::mousePressEvent(QMouseEvent* event) {
  setFocus();
  if (event->button() != Qt::LeftButton) return;
  pressed_ = event->pos();
  const QPointF at = event->position() - QPointF(kMargin, kMargin);
  if (const BlockArt::Head* head = HeadAt(at)) {
    Choose(head->line);
    emit LineChosen(head->line);
  }
}

void BlocksView::mouseReleaseEvent(QMouseEvent* event) {
  if (!pressed_ || event->button() != Qt::LeftButton) return;
  pressed_.reset();
  const BlockArt::Slot* slot =
      SlotAt(event->position() - QPointF(kMargin, kMargin));
  if (slot != nullptr && slot->field) Write(BlockArt::Slot(*slot));
}

void BlocksView::mouseDoubleClickEvent(QMouseEvent* event) {
  const BlockArt::Slot* slot =
      SlotAt(event->position() - QPointF(kMargin, kMargin));
  if (slot != nullptr) Write(BlockArt::Slot(*slot));
}

void BlocksView::mouseMoveEvent(QMouseEvent* event) {
  if (!pressed_ || (event->pos() - *pressed_).manhattanLength() <
                       QApplication::startDragDistance()) {
    return;
  }
  const BlockArt::Head* head =
      HeadAt(QPointF(*pressed_) - QPointF(kMargin, kMargin));
  pressed_.reset();
  if (head == nullptr || head->top) return;
  const auto all = json::Parse(blocks_);
  const json::Value* block = all ? json::At(*all, head->pointer) : nullptr;
  if (block == nullptr) return;
  auto* data = new QMimeData;
  data->setData(kMoved, QByteArray::fromStdString(head->pointer));
  auto* drag = new QDrag(this);
  drag->setMimeData(data);
  drag->setPixmap(BlockPalette::PictureOf(*block, devicePixelRatioF()));
  drag->setHotSpot({12, 12});
  drag->exec(Qt::MoveAction);
}

void BlocksView::keyPressEvent(QKeyEvent* event) {
  if (event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace) {
    TakeChosen();
    return;
  }
  if (event->key() == Qt::Key_Down || event->key() == Qt::Key_Up) {
    const bool down = event->key() == Qt::Key_Down;
    const BlockArt::Head* next = nullptr;
    for (const BlockArt::Head& h : art_.heads()) {
      const bool past = down ? h.line > chosen_ : h.line < chosen_;
      if (past && (next == nullptr ||
                   (down ? h.line < next->line : h.line > next->line))) {
        next = &h;
      }
    }
    if (next != nullptr) {
      Choose(next->line);
      emit LineChosen(next->line);
    }
    return;
  }
  QWidget::keyPressEvent(event);
}

void BlocksView::contextMenuEvent(QContextMenuEvent* event) {
  const QPointF at = QPointF(event->pos()) - QPointF(kMargin, kMargin);
  const BlockArt::Head* head = HeadAt(at);
  if (head == nullptr || head->hat) return;
  Choose(head->line);
  emit LineChosen(head->line);
  QMenu menu(this);
  const QAction* take = menu.addAction("Delete this block");
  if (menu.exec(event->globalPos()) == take) TakeChosen();
}

// ---- writing in a slot

void BlocksView::Write(const BlockArt::Slot& slot) {
  const QRect rect = slot.rect.translated(kMargin, kMargin).toAlignedRect();
  if (slot.lines) {
    auto* edit = new LinesEdit(this);
    edit->setObjectName("SlotEdit");
    edit->setFont(qtui::MonospaceFont(9));
    edit->setPlainText(Q(slot.text));
    edit->setGeometry(rect.adjusted(-2, -2, 160, 60));
    edit->installEventFilter(new WhenLeft(
        edit, [this, edit, pointer = slot.pointer, was = slot.text] {
          const std::string now = edit->toPlainText().toStdString();
          edit->deleteLater();
          if (!edit->dropped() && now != was) {
            Tell(forge::ChangeSlot(blocks_, pointer, now));
          }
        }));
    edit->show();
    edit->setFocus();
    return;
  }
  auto* edit = new QLineEdit(Q(slot.text), this);
  edit->setObjectName("SlotEdit");
  edit->setGeometry(QRect(rect.left() - 4, rect.center().y() - 15,
                          std::max(rect.width() + 24, 96), 30));
  connect(edit, &QLineEdit::editingFinished, this,
          [this, edit, pointer = slot.pointer, was = slot.text] {
            edit->disconnect(this);  // once: hiding it finishes it again
            const std::string now = edit->text().trimmed().toStdString();
            edit->deleteLater();
            if (now != was) Tell(forge::ChangeSlot(blocks_, pointer, now));
          });
  auto* leave = new QAction(edit);
  leave->setShortcut(Qt::Key_Escape);
  leave->setShortcutContext(Qt::WidgetShortcut);
  connect(leave, &QAction::triggered, edit, [this, edit] {
    edit->disconnect(this);
    edit->deleteLater();
  });
  edit->addAction(leave);
  edit->selectAll();
  edit->show();
  edit->setFocus();
}

// ---- what is dragged here

std::optional<BlocksView::Target> BlocksView::TargetOf(const QMimeData& data,
                                                       QPointF at) const {
  at -= QPointF(kMargin, kMargin);
  if (data.hasFormat(BlockPalette::kEntry)) {
    const auto word = json::Parse(Held(data, BlockPalette::kEntry));
    const json::Value* shape = word ? word->Find("shape") : nullptr;
    if (shape == nullptr) return std::nullopt;
    if (shape->text == "top") {  // over all there is, wherever it is let go
      return Target{"", 0, QRectF(0, -8, 176, 4)};
    }
    if (shape->text == "reporter" || shape->text == "boolean") {
      const BlockArt::Slot* slot = SlotAt(at);
      if (slot != nullptr && !slot->lines) {
        return Target{slot->pointer, -1, slot->rect};
      }
      if (word->Find("set") == nullptr) return std::nullopt;  // no step
    }
  } else if (!data.hasFormat(kMoved)) {
    return std::nullopt;
  }
  const std::string moved = Held(data, kMoved);
  std::optional<Target> best;
  double nearest = std::numeric_limits<double>::max();
  for (const BlockArt::Place& p : art_.places()) {
    if (!moved.empty() && p.body.starts_with(moved + "/")) continue;
    // Down counts more than across; a place to the right only when there.
    const double across = at.x() < p.at.x() ? p.at.x() - at.x() : 0;
    const double deep = at.x() > p.at.x() ? (at.x() - p.at.x()) * 0.02 : 0;
    const double far = std::abs(at.y() - p.at.y()) + across * 0.6 + deep;
    if (far < nearest) {
      nearest = far;
      best =
          Target{p.body, p.index, QRectF(p.at.x(), p.at.y() - 2, p.width, 4)};
    }
  }
  return best;
}

void BlocksView::dragEnterEvent(QDragEnterEvent* event) {
  if (event->mimeData()->hasFormat(BlockPalette::kEntry) ||
      event->mimeData()->hasFormat(kMoved)) {
    event->acceptProposedAction();
  }
}

void BlocksView::dragMoveEvent(QDragMoveEvent* event) {
  target_ = TargetOf(*event->mimeData(), event->position());
  // Also with no place for it: letting it go then says why.
  event->setAccepted(event->mimeData()->hasFormat(BlockPalette::kEntry) ||
                     target_.has_value());
  update();
}

void BlocksView::dragLeaveEvent(QDragLeaveEvent* /*event*/) {
  target_.reset();
  update();
}

void BlocksView::dropEvent(QDropEvent* event) {
  const auto target = TargetOf(*event->mimeData(), event->position());
  target_.reset();
  update();
  if (!target) {
    if (event->mimeData()->hasFormat(BlockPalette::kEntry)) {
      Tell(forge::PutWord(blocks_, "", 0,
                          Held(*event->mimeData(), BlockPalette::kEntry)));
    }
    return;
  }
  event->acceptProposedAction();
  if (event->mimeData()->hasFormat(kMoved)) {
    Tell(forge::MoveBlock(blocks_, Held(*event->mimeData(), kMoved),
                          target->pointer, target->index));
    return;
  }
  const std::string entry = Held(*event->mimeData(), BlockPalette::kEntry);
  if (target->index >= 0) {
    Tell(forge::PutWord(blocks_, target->pointer, target->index, entry));
  } else if (const auto word = json::Parse(entry)) {
    Tell(forge::ChangeSlot(blocks_, target->pointer,
                           word->Find("script")->text));
  }
}

// ---- drawing

void BlocksView::paintEvent(QPaintEvent* event) {
  const qtui::Colors& c = qtui::Current();
  QPainter painter(this);
  painter.fillRect(event->rect(), c.background);
  painter.setPen(QPen(c.grid, 2));
  for (int x = event->rect().left() / 16 * 16; x < event->rect().right();
       x += 16) {
    for (int y = event->rect().top() / 16 * 16; y < event->rect().bottom();
         y += 16) {
      painter.drawPoint(x, y);
    }
  }
  painter.translate(kMargin, kMargin);
  art_.Paint(painter, chosen_, bad_);
  if (target_) {
    painter.setPen(QPen(c.accent, 3));
    painter.setBrush(Qt::NoBrush);
    if (target_->index < 0) {
      painter.drawRoundedRect(target_->mark.adjusted(-2, -2, 2, 2), 8, 8);
    } else {
      painter.drawLine(target_->mark.topLeft() + QPointF(0, 2),
                       target_->mark.topRight() + QPointF(0, 2));
    }
  }
}

void BlocksView::changeEvent(QEvent* event) {
  QWidget::changeEvent(event);
  if (qtui::IsSchemeChange(*event)) Lay();
}

}  // namespace gps::ui
