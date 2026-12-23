// codeview.cc – see codeview.h.
// SPDX-License-Identifier: MIT
#include "ui/codeview/codeview.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <QAbstractItemView>
#include <QColor>
#include <QCompleter>
#include <QEvent>
#include <QFontMetrics>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QList>
#include <QPaintEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPoint>
#include <QRect>
#include <QResizeEvent>
#include <QScrollBar>
#include <QSize>
#include <QStandardItem>
#include <QStandardItemModel>
#include <QString>
#include <QSyntaxHighlighter>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
#include <QToolTip>
#include <QWheelEvent>
#include <QWidget>
#include <Qt>

#include "qtui/theme.h"

namespace gps::ui {
namespace {

QString Q(const std::string& text) { return QString::fromStdString(text); }

bool IsLetter(QChar c) { return c.isLetter() || c == '_'; }
bool IsWord(QChar c) { return c.isLetterOrNumber() || c == '_'; }

const std::set<std::string_view>& Keywords(CodeView::Language language) {
  static const std::set<std::string_view> kScript{
      "on",  "for",      "in",   "if",    "elif",   "else", "while",
      "and", "or",       "not",  "pass",  "drop",   "stop", "break",
      "cpp", "continue", "True", "False", "return", "def"};
  static const std::set<std::string_view> kCpp{
      "auto",     "bool",        "break",     "case",      "catch",
      "char",     "class",       "const",     "constexpr", "continue",
      "default",  "delete",      "do",        "double",    "else",
      "enum",     "explicit",    "false",     "final",     "float",
      "for",      "if",          "inline",    "int",       "int32_t",
      "int64_t",  "long",        "namespace", "new",       "nullptr",
      "override", "private",     "public",    "return",    "size_t",
      "static",   "static_cast", "struct",    "switch",    "template",
      "this",     "true",        "try",       "uint32_t",  "uint64_t",
      "uint8_t",  "unsigned",    "using",     "void",      "while"};
  return language == CodeView::Language::kScript ? kScript : kCpp;
}

}  // namespace

// The colours of the words, line by line.
class CodeColors : public QSyntaxHighlighter {
 public:
  CodeColors(QTextDocument* document, CodeView::Language language)
      : QSyntaxHighlighter(document), language_(language) {}

  void SetDim() {
    dim_ = true;
    rehighlight();
  }
  void SetNames(const std::vector<std::string>& names) {
    std::set<std::string> now(names.begin(), names.end());
    if (now == names_) return;
    names_ = std::move(now);
    rehighlight();
  }

 protected:
  void highlightBlock(const QString& text) override {
    const qtui::Colors& c = qtui::Current();
    const bool script = language_ == CodeView::Language::kScript;
    if (dim_) {
      setFormat(0, static_cast<int>(text.size()), c.muted);
      return;
    }
    int i = 0;
    while (i < text.size()) {
      const int from = i;
      if (script ? text[i] == '#' : text.mid(i, 2) == "//") {
        setFormat(i, static_cast<int>(text.size()) - i, c.muted);
        return;
      }
      if (text[i] == '"') {
        for (++i; i < text.size() && text[i] != '"'; ++i) {
          if (text[i] == '\\') ++i;
        }
        i = std::min(i + 1, static_cast<int>(text.size()));
        setFormat(from, i - from, c.code_text);
      } else if (IsLetter(text[i])) {
        while (i < text.size() && IsWord(text[i])) ++i;
        const std::string word = text.mid(from, i - from).toStdString();
        if (Keywords(language_).contains(word)) {
          setFormat(from, i - from, c.code_keyword);
        } else if (names_.contains(word)) {
          setFormat(from, i - from, c.code_name);
        }
      } else if (text[i].isDigit()) {
        while (i < text.size() && (IsWord(text[i]) || text[i] == '.')) ++i;
        setFormat(from, i - from, c.code_number);
      } else {
        ++i;
      }
    }
  }

 private:
  CodeView::Language language_;
  std::set<std::string> names_;
  bool dim_ = false;
};

namespace {

class Numbers : public QWidget {
 public:
  explicit Numbers(CodeView* view) : QWidget(view), view_(view) {}
  QSize sizeHint() const override { return {view_->NumbersWidth(), 0}; }

 protected:
  void paintEvent(QPaintEvent* event) override { view_->PaintNumbers(event); }

 private:
  CodeView* view_;
};

}  // namespace

CodeView::CodeView(Language language, QWidget* parent)
    : QPlainTextEdit(parent),
      colors_(new CodeColors(document(), language)),
      numbers_(new Numbers(this)),
      completer_(new QCompleter(this)),
      words_(new QStandardItemModel(this)) {
  setObjectName("CodeView");
  setFont(qtui::MonospaceFont(10));
  setLineWrapMode(NoWrap);
  setTabChangesFocus(false);
  completer_->setModel(words_);
  completer_->setWidget(this);
  completer_->setCompletionRole(Qt::UserRole);
  completer_->setCaseSensitivity(Qt::CaseInsensitive);
  connect(completer_, qOverload<const QModelIndex&>(&QCompleter::activated),
          this, [this](const QModelIndex& index) {
            Take(index.data(Qt::UserRole).toString());
          });
  connect(this, &QPlainTextEdit::textChanged, this, [this] {
    QString now = toPlainText();
    if (now == text_) return;  // its colours
    text_ = std::move(now);
    if (grows_) updateGeometry();
    if (!showing_) emit Edited();
  });
  connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this] {
    const int line = textCursor().blockNumber() + 1;
    if (line == line_) return;
    line_ = line;
    if (!showing_) emit LineChosen(line);
  });
  connect(this, &QPlainTextEdit::blockCountChanged, this,
          [this] { setViewportMargins(NumbersWidth(), 0, 0, 0); });
  connect(this, &QPlainTextEdit::updateRequest, this,
          [this](const QRect& rect, int dy) {
            if (dy != 0) {
              numbers_->scroll(0, dy);
            } else {
              numbers_->update(0, rect.y(), numbers_->width(), rect.height());
            }
          });
  setViewportMargins(NumbersWidth(), 0, 0, 0);
}

CodeView::~CodeView() = default;

std::string CodeView::Code() const { return toPlainText().toStdString(); }

void CodeView::ShowCode(const std::string& code) {
  if (code == Code()) return;
  showing_ = true;
  setPlainText(Q(code));
  line_ = 1;
  showing_ = false;
  Decorate();
}

void CodeView::Replace(const std::string& code) {
  if (code == Code()) return;
  const int line = textCursor().blockNumber();
  QTextCursor all(document());
  all.beginEditBlock();
  all.select(QTextCursor::Document);
  all.insertText(Q(code));
  all.endEditBlock();
  const QTextBlock block = document()->findBlockByNumber(
      std::min(line, document()->blockCount() - 1));
  setTextCursor(QTextCursor(block));
}

void CodeView::SetMarks(const std::vector<Mark>& marks) {
  marks_ = marks;
  Decorate();
}

void CodeView::Light(int first, int last) {
  lit_first_ = first;
  lit_last_ = last;
  Decorate();
  if (first <= 0 || grows_ || !isReadOnly()) return;
  // What is only read follows; where the person writes stays.
  const QTextBlock block = document()->findBlockByNumber(first - 1);
  if (block.isValid()) {
    verticalScrollBar()->setValue(std::max(0, first - 4));
  }
}

void CodeView::SetFirstLine(int number) {
  first_line_ = number;
  setViewportMargins(NumbersWidth(), 0, 0, 0);
  numbers_->update();
}

void CodeView::SetWords(const std::vector<Word>& words) {
  words_->clear();
  for (const Word& w : words) {
    auto* item =
        new QStandardItem(Q(w.word + (w.about.empty() ? "" : "   " + w.about)));
    item->setData(Q(w.word), Qt::UserRole);
    words_->appendRow(item);
  }
}

void CodeView::SetNames(const std::vector<std::string>& names) {
  colors_->SetNames(names);
}

void CodeView::SetDim() { colors_->SetDim(); }

void CodeView::GoTo(int line, int column) {
  const QTextBlock block = document()->findBlockByNumber(line - 1);
  if (!block.isValid()) return;
  QTextCursor cursor(block);
  cursor.setPosition(block.position() +
                     std::clamp(column - 1, 0, block.length() - 1));
  setTextCursor(cursor);
  ensureCursorVisible();
}

void CodeView::InsertAfterLine(const std::string& lines) {
  QTextCursor cursor = textCursor();
  const QString line = cursor.block().text();
  int indent = 0;
  while (indent < line.size() && line[indent] == ' ') ++indent;
  if (line.trimmed().endsWith(':')) indent += 4;
  QString text;
  for (const QString& l : Q(lines).split('\n')) {
    if (!l.isEmpty()) text += "\n" + QString(indent, ' ') + l;
  }
  cursor.movePosition(QTextCursor::EndOfBlock);
  cursor.insertText(text);
  setTextCursor(cursor);
  ensureCursorVisible();
}

void CodeView::ReplaceWord(int line, int column, const std::string& word) {
  const QTextBlock block = document()->findBlockByNumber(line - 1);
  const QString text = block.text();
  if (!block.isValid() || column < 1 || column > text.size()) return;
  int end = column - 1;
  while (end < text.size() && IsWord(text[end])) ++end;
  QTextCursor cursor(block);
  cursor.setPosition(block.position() + column - 1);
  cursor.setPosition(block.position() + end, QTextCursor::KeepAnchor);
  cursor.insertText(Q(word));
}

void CodeView::SetGrows() {
  grows_ = true;
  setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  updateGeometry();
}

QSize CodeView::sizeHint() const {
  if (!grows_) return QPlainTextEdit::sizeHint();
  const QMargins m = contentsMargins();
  double tall = 0;
  int widest = 0;
  for (QTextBlock b = document()->begin(); b.isValid(); b = b.next()) {
    widest = std::max(widest, fontMetrics().horizontalAdvance(b.text()));
    tall += blockBoundingRect(b).height();
  }
  const int margins = static_cast<int>(2 * document()->documentMargin());
  const bool scrolls = widest + margins > viewport()->width();
  return {200, static_cast<int>(std::ceil(tall)) + m.top() + m.bottom() +
                   margins + 2 +
                   (scrolls ? horizontalScrollBar()->sizeHint().height() : 0)};
}

QSize CodeView::minimumSizeHint() const {
  return grows_ ? QSize(80, sizeHint().height())
                : QPlainTextEdit::minimumSizeHint();
}

int CodeView::NumbersWidth() const {
  const int last = first_line_ + std::max(1, blockCount()) - 1;
  const int digits =
      std::max(3, static_cast<int>(QString::number(last).size()));
  return 20 + digits * fontMetrics().horizontalAdvance('9');
}

void CodeView::PaintNumbers(QPaintEvent* event) {
  const qtui::Colors& c = qtui::Current();
  QPainter painter(numbers_);
  painter.setFont(font());
  QTextBlock block = firstVisibleBlock();
  int top =
      qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
  while (block.isValid() && top <= event->rect().bottom()) {
    const int height = qRound(blockBoundingRect(block).height());
    const int line = block.blockNumber() + 1;
    const bool bad = std::any_of(
        marks_.begin(), marks_.end(),
        [line](const Mark& m) { return m.line == line && m.error; });
    painter.setPen(bad ? c.error : c.muted);
    painter.drawText(0, top, numbers_->width() - 12, fontMetrics().height(),
                     Qt::AlignRight | Qt::AlignTop,
                     QString::number(first_line_ + line - 1));
    top += height;
    block = block.next();
  }
}

void CodeView::changeEvent(QEvent* event) {
  QPlainTextEdit::changeEvent(event);
  if (qtui::IsSchemeChange(*event)) {
    colors_->rehighlight();
    Decorate();
  }
}

void CodeView::resizeEvent(QResizeEvent* event) {
  QPlainTextEdit::resizeEvent(event);
  const QRect r = contentsRect();
  numbers_->setGeometry(r.left(), r.top(), NumbersWidth(), r.height());
  // Narrower, its lines may need a scroll bar under them.
  if (grows_ && event->size().width() != event->oldSize().width()) {
    updateGeometry();
  }
}

void CodeView::wheelEvent(QWheelEvent* event) {
  if (grows_ && event->angleDelta().x() == 0) {
    event->ignore();  // what holds it scrolls
  } else {
    QPlainTextEdit::wheelEvent(event);
  }
}

bool CodeView::viewportEvent(QEvent* event) {
  if (event->type() == QEvent::ToolTip) {
    const auto* help = static_cast<QHelpEvent*>(event);
    const int line = cursorForPosition(help->pos()).blockNumber() + 1;
    QString text;
    for (const Mark& m : marks_) {
      if (m.line == line) text += (text.isEmpty() ? "" : "\n") + Q(m.message);
    }
    QToolTip::showText(help->globalPos(), text, this);
    return true;
  }
  return QPlainTextEdit::viewportEvent(event);
}

void CodeView::keyPressEvent(QKeyEvent* event) {
  if (completer_->popup()->isVisible()) {
    switch (event->key()) {
      case Qt::Key_Enter:
      case Qt::Key_Return:
      case Qt::Key_Escape:
      case Qt::Key_Tab:
      case Qt::Key_Backtab:
        event->ignore();  // the list's
        return;
      default:
        break;
    }
  }
  if (isReadOnly()) {
    QPlainTextEdit::keyPressEvent(event);
    return;
  }
  QTextCursor cursor = textCursor();
  if (event->key() == Qt::Key_Space &&
      event->modifiers() == Qt::ControlModifier) {
    Offer(true);
    return;
  }
  if (event->key() == Qt::Key_Tab && !cursor.hasSelection()) {
    cursor.insertText(QString(4 - cursor.positionInBlock() % 4, ' '));
    return;
  }
  const QString before = cursor.block().text().left(cursor.positionInBlock());
  if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) &&
      event->modifiers() == Qt::NoModifier) {
    int indent = 0;
    while (indent < before.size() && before[indent] == ' ') ++indent;
    const QString line = before.trimmed();
    if (line.endsWith(':') || line.endsWith('{')) indent += 4;
    cursor.insertText("\n" + QString(indent, ' '));
    setTextCursor(cursor);
    ensureCursorVisible();
    return;
  }
  if (event->key() == Qt::Key_Backspace && !cursor.hasSelection() &&
      !before.isEmpty() && before.trimmed().isEmpty()) {
    const int back = (static_cast<int>(before.size()) - 1) % 4 + 1;
    cursor.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor, back);
    cursor.removeSelectedText();
    return;
  }
  QPlainTextEdit::keyPressEvent(event);
  const QString typed = event->text();
  if (!typed.isEmpty() && (IsWord(typed[0]) || typed[0] == '.' ||
                           event->key() == Qt::Key_Backspace)) {
    Offer(false);
  } else if (!typed.isEmpty()) {
    completer_->popup()->hide();
  }
}

// The word being typed: "p.r" is one, as the words offered are.
void CodeView::Offer(bool asked) {
  const QTextCursor cursor = textCursor();
  const QString before = cursor.block().text().left(cursor.positionInBlock());
  auto from = before.size();
  while (from > 0 && (IsWord(before[from - 1]) || before[from - 1] == '.')) {
    --from;
  }
  const QString word = before.mid(from);
  completer_->setCompletionPrefix(word);
  const QAbstractItemModel& fits = *completer_->completionModel();
  const int found = fits.rowCount();
  // Enter takes what is offered: nothing is, unasked, once the word is one
  // that can stand as it is, a number or a word of the list. Enter then ends
  // the line.
  bool whole = !word.isEmpty() && word[0].isDigit();
  for (int i = 0; i < found && !whole; ++i) {
    whole = fits.index(i, 0).data(Qt::UserRole).toString() == word;
  }
  const bool comment = before.contains('#') || before.contains("//");
  if (found == 0 || (!asked && (word.isEmpty() || whole || comment))) {
    completer_->popup()->hide();
    return;
  }
  QAbstractItemView* popup = completer_->popup();
  popup->setCurrentIndex(completer_->completionModel()->index(0, 0));
  QRect at = cursorRect();
  at.translate(viewport()->pos());
  at.setWidth(popup->sizeHintForColumn(0) + 32);
  completer_->complete(at);
}

void CodeView::Take(const QString& word) {
  QTextCursor cursor = textCursor();
  cursor.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor,
                      static_cast<int>(completer_->completionPrefix().size()));
  cursor.insertText(word);
  setTextCursor(cursor);
}

void CodeView::Decorate() {
  const qtui::Colors& c = qtui::Current();
  QList<QTextEdit::ExtraSelection> all;
  for (int line = lit_first_; line > 0 && line <= lit_last_; ++line) {
    const QTextBlock block = document()->findBlockByNumber(line - 1);
    if (!block.isValid()) break;
    QTextEdit::ExtraSelection s;
    s.cursor = QTextCursor(block);
    s.format.setBackground(c.accent_soft);
    s.format.setProperty(QTextFormat::FullWidthSelection, true);
    all.append(s);
  }
  for (const Mark& m : marks_) {
    const QTextBlock block = document()->findBlockByNumber(m.line - 1);
    if (m.line <= 0 || !block.isValid()) continue;
    const QString text = block.text();
    const auto size = static_cast<int>(text.size());
    int from = std::clamp(m.column - 1, 0, std::max(0, size - 1));
    int to = from;
    if (m.column <= 0) {
      while (from < size && text[from] == ' ') ++from;
      to = size;
    } else {
      while (to < size && IsWord(text[to])) ++to;
      if (to == from) to = std::min(from + 1, size);
    }
    QTextEdit::ExtraSelection s;
    s.cursor = QTextCursor(block);
    s.cursor.setPosition(block.position() + from);
    s.cursor.setPosition(block.position() + to, QTextCursor::KeepAnchor);
    s.format.setUnderlineStyle(QTextCharFormat::WaveUnderline);
    s.format.setUnderlineColor(m.error ? c.error : c.warning);
    all.append(s);
  }
  setExtraSelections(all);
  numbers_->update();
}

}  // namespace gps::ui
