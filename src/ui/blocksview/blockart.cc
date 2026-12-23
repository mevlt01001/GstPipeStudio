// blockart.cc – see blockart.h.
// SPDX-License-Identifier: MIT
#include "ui/blocksview/blockart.h"

#include <algorithm>
#include <cstddef>
#include <set>
#include <string>
#include <vector>

#include <QBrush>
#include <QColor>
#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <Qt>

#include "json/json.h"
#include "qtui/theme.h"

namespace gps::ui {
namespace {

using json::Value;

constexpr double kGap = 7;      // between a sentence's words
constexpr double kSide = 13;    // beside a statement's sentence
constexpr double kArm = 14;     // a C block's
constexpr double kFoot = 15;    // under a C block's last body
constexpr double kBetween = 2;  // two statements
constexpr double kRadius = 6;
constexpr double kEmpty = 34;  // a body that does nothing yet
constexpr double kEmptyWidth = 176;

QString Q(const std::string& text) { return QString::fromStdString(text); }

QFont WordFont() {
  QFont font = qtui::UiFont(10);
  font.setWeight(QFont::Medium);
  return font;
}

std::string Text(const Value& v, const char* key) {
  const Value* m = v.Find(key);
  return m == nullptr ? "" : m->text;
}

int LineOf(const Value& v) {
  const Value* line = v.Find("line");
  return line == nullptr ? 0 : static_cast<int>(line->number);
}

bool OnlyPass(const Value& body) {
  return body.items.empty() ||
         (body.items.size() == 1 && Text(body.items[0], "block") == "pass");
}

QPainterPath Tabbed(const QRectF& r, bool hat, double tab_x) {
  QPainterPath path;
  path.setFillRule(Qt::WindingFill);
  if (hat) {
    path.addRoundedRect(r.adjusted(0, 0, 0, -8), 20, 20);
    path.addRoundedRect(r.adjusted(0, 20, 0, 0), kRadius, kRadius);
  } else {
    path.addRoundedRect(r, kRadius, kRadius);
  }
  if (tab_x >= 0) {
    path.addRoundedRect(QRectF(r.left() + tab_x, r.bottom() - 4, 18, 8), 3, 3);
  }
  return path.simplified();
}

QPainterPath Hexagon(const QRectF& r) {
  const double in = std::min(11.0, r.height() / 2);
  QPainterPath path(QPointF(r.left(), r.center().y()));
  path.lineTo(r.left() + in, r.top());
  path.lineTo(r.right() - in, r.top());
  path.lineTo(r.right(), r.center().y());
  path.lineTo(r.right() - in, r.bottom());
  path.lineTo(r.left() + in, r.bottom());
  path.closeSubpath();
  return path;
}

}  // namespace

struct BlockArt::Node {
  enum class Form { kWord, kRound, kHexagon, kField };
  Form form = Form::kWord;
  QString text;            // a word's, a field's, a name's
  std::vector<Node> kids;  // or a sentence
  QColor fill;
  std::string pointer, script;
  bool mono = false;
  bool given = false;  // a name this block gives: a click writes in it
  double width = 0, height = 0;
};

BlockArt::Node BlockArt::Word(const QString& text) const {
  Node n;
  n.text = text;
  const QFontMetricsF metrics(WordFont());
  n.width = metrics.horizontalAdvance(text);
  n.height = metrics.height();
  return n;
}

BlockArt::Node BlockArt::Field(const std::string& text,
                               const std::string& pointer,
                               const std::string& script) const {
  Node n = Word(Q(text));
  n.form = Node::Form::kField;
  n.width = std::max(n.width, 8.0) + 18;
  n.height += 6;
  n.pointer = pointer;
  n.script = script;
  return n;
}

BlockArt::Node BlockArt::ValueNode(const Value& v,
                                   const std::string& pointer) const {
  const std::string block = Text(v, "block");
  if (block == "number" || block == "text" || block == "bool") {
    return Field(Text(v, "value"), pointer, Text(v, "script"));
  }
  Node n;
  n.form =
      Text(v, "shape") == "boolean" ? Node::Form::kHexagon : Node::Form::kRound;
  n.fill = qtui::FamilyColor(Text(v, "family"));
  n.pointer = pointer;
  n.script = Text(v, "script");
  if (block == "name") {  // or what it can only be: "the pixel"
    const std::string known = Text(v, "phrase");
    const Node word = Word(Q(known.empty() ? Text(v, "name") : known));
    n.text = word.text;
    n.width = word.width + 18;
    n.height = word.height + 6;
    return n;
  }
  n.kids = Sentence(Text(v, "phrase"), v, pointer);
  n.width = RowWidth(n.kids) + (n.form == Node::Form::kHexagon ? 28 : 20);
  n.height = RowHeight(n.kids) + 7;
  return n;
}

// "set {target} to {value}": its words, and a node for each slot.
std::vector<BlockArt::Node> BlockArt::Sentence(
    const std::string& phrase, const Value& v,
    const std::string& pointer) const {
  std::vector<Node> row;
  size_t at = 0;
  while (at < phrase.size()) {
    const size_t open = std::min(phrase.find('{', at), phrase.size());
    const QString words = Q(phrase.substr(at, open - at)).trimmed();
    if (!words.isEmpty()) row.push_back(Word(words));
    if (open == phrase.size()) break;
    const size_t close = std::min(phrase.find('}', open), phrase.size());
    const std::string slot = "/" + phrase.substr(open + 1, close - open - 1);
    const Value* held = json::At(v, slot);
    if (held != nullptr && held->type == Value::Type::kObject) {
      row.push_back(ValueNode(*held, pointer + slot));
    } else if (held != nullptr) {  // a name the block gives
      Node n = Field(held->text.empty() ? "nothing" : held->text,
                     pointer + slot, held->text);
      n.form = Node::Form::kRound;
      n.fill = QColor(0, 0, 0, 60);
      n.given = true;
      row.push_back(n);
    }
    at = close + 1;
  }
  return row;
}

double BlockArt::RowWidth(const std::vector<Node>& row) const {
  double width = 0;
  for (const Node& n : row) width += n.width + kGap;
  return std::max(0.0, width - kGap);
}

double BlockArt::RowHeight(const std::vector<Node>& row) const {
  double height = 20;
  for (const Node& n : row) height = std::max(height, n.height);
  return height;
}

void BlockArt::DrawRow(const std::vector<Node>& row, double x, double middle,
                       const QColor& ink) {
  for (const Node& n : row) {
    DrawNode(n, x, middle, ink);
    x += n.width + kGap;
  }
}

void BlockArt::DrawNode(const Node& n, double x, double middle,
                        const QColor& ink) {
  const QRectF rect(x, middle - n.height / 2, n.width, n.height);
  if (n.form == Node::Form::kWord) {
    items_.push_back({.pen = ink, .text = n.text, .rect = rect});
    return;
  }
  const bool field = n.form == Node::Form::kField;
  Item shape;
  if (n.form == Node::Form::kHexagon) {
    shape.path = Hexagon(rect);
  } else {
    const double round = field ? 5 : n.height / 2;
    shape.path.addRoundedRect(rect, round, round);
  }
  shape.fill = field ? QColor(Qt::white) : n.fill;
  shape.pen = field ? QColor(Qt::transparent) : QColor(255, 255, 255, 80);
  items_.push_back(shape);
  slots_.push_back({rect, n.pointer, n.script, field || n.given, false});
  if (n.kids.empty()) {
    items_.push_back({.pen = field ? QColor("#181a1f") : QColor(Qt::white),
                      .text = n.text,
                      .rect = rect.adjusted(9, 0, -9, 0)});
  } else {
    DrawRow(n.kids, x + (n.width - RowWidth(n.kids)) / 2, middle, Qt::white);
  }
}

void BlockArt::Reach(double x, double y) {
  size_.setWidth(std::max(size_.width(), x));
  size_.setHeight(std::max(size_.height(), y));
}

double BlockArt::Body(const Value& body, const std::string& pointer, double x,
                      double y) {
  y += kBetween;
  if (OnlyPass(body)) {
    const QRectF rect(x, y, kEmptyWidth, kEmpty);
    Item hole;
    hole.path.addRoundedRect(rect, kRadius, kRadius);
    hole.pen = qtui::Current().line_strong;
    hole.dashed = true;
    items_.push_back(hole);
    items_.push_back({.pen = qtui::Current().muted,
                      .text = "Drag a block here",
                      .rect = rect.adjusted(kSide, 0, 0, 0)});
    double right = rect.right();
    if (!body.items.empty() && body.items[0].Find("note") != nullptr) {
      const Node words = Word(Q("— " + Text(body.items[0], "note")));
      const QRectF aside(right + kGap, y, words.width, kEmpty);
      items_.push_back(
          {.pen = qtui::Current().muted, .text = words.text, .rect = aside});
      right = aside.right();
    }
    places_.push_back({rect.topLeft(), kEmptyWidth, pointer, 0});
    Reach(right, rect.bottom());
    return rect.bottom() + kBetween;
  }
  for (size_t i = 0; i < body.items.size(); ++i) {
    places_.push_back({QPointF(x, y - kBetween / 2), kEmptyWidth, pointer,
                       static_cast<int>(i)});
    y = Statement(body.items[i], pointer + "/" + std::to_string(i), x, y) +
        kBetween;
  }
  places_.push_back({QPointF(x, y - kBetween / 2), kEmptyWidth, pointer,
                     static_cast<int>(body.items.size())});
  return y;
}

double BlockArt::Holder(const Value& s, const std::string& pointer,
                        const std::vector<std::string>& phrases,
                        const std::vector<std::string>& bodies, bool edge,
                        double x, double y) {
  const QColor fill = qtui::FamilyColor(Text(s, "family"));
  const size_t behind = items_.size();  // its shape goes under what it holds
  QPainterPath path;
  path.setFillRule(Qt::WindingFill);
  const double top = y;
  for (size_t i = 0; i < bodies.size(); ++i) {
    const std::vector<Node> row = Sentence(phrases[i], s, pointer);
    const double height = RowHeight(row) + (edge ? 20 : 12);
    const QRectF head(x, y, std::max(120.0, RowWidth(row) + 2 * kSide), height);
    path.addPath(Tabbed(head, edge && i == 0, kArm + 18));
    if (i == 0) {
      heads_.push_back(
          {head, pointer, LineOf(s), edge, Text(s, "block") == "hook"});
    }
    DrawRow(row, x + kSide, head.center().y() + (edge ? 2 : 0), Qt::white);
    Reach(head.right(), head.bottom());
    const Value* body = json::At(s, bodies[i]);
    y = Body(body == nullptr ? Value{} : *body, pointer + bodies[i], x + kArm,
             head.bottom());
  }
  path.addRect(QRectF(x, top + (edge ? 24 : kRadius), kArm,
                      y - top - (edge ? 24 : kRadius)));
  path.addPath(Tabbed(QRectF(x, y, 120, kFoot), false, edge ? -1 : 18));
  items_.insert(items_.begin() + static_cast<std::ptrdiff_t>(behind),
                {.path = path.simplified(),
                 .fill = fill,
                 .pen = Qt::transparent,
                 .line = LineOf(s)});
  Reach(x + 120, y + kFoot);
  return y + kFoot;
}

double BlockArt::Statement(const Value& s, const std::string& pointer, double x,
                           double y) {
  const std::string block = Text(s, "block");
  if (block == "if") {
    std::vector<std::string> phrases, bodies;
    if (const Value* all = s.Find("phrases")) {
      for (size_t i = 0; i < all->items.size(); ++i) {
        phrases.push_back(all->items[i].text);
        bodies.push_back("/bodies/" + std::to_string(i));
      }
    }
    return Holder(s, pointer, phrases, bodies, false, x, y);
  }
  const bool top = block == "hook" || block == "function";
  if (block == "for" || block == "while" || top) {
    return Holder(s, pointer, {Text(s, "phrase")}, {"/body"}, top, x, y);
  }

  const bool note = block == "note", keep = block == "keep";
  QColor fill = qtui::FamilyColor(Text(s, "family"));
  const qtui::Colors& c = qtui::Current();
  std::vector<Node> row;
  if (note) {
    fill = c.note;
    Node text = Word(Q(Text(s, "text")));
    text.pointer = pointer + "/text";
    row.push_back(text);
  } else if (block == "cpp") {
    row.push_back(Word("C++"));
    QStringList lines;
    if (const Value* all = s.Find("lines")) {
      for (const Value& l : all->items) lines << Q(l.text);
    }
    Node code;
    const QFontMetricsF metrics(qtui::MonospaceFont(9));
    for (const QString& l : lines) {
      code.width = std::max(code.width, metrics.horizontalAdvance(l));
    }
    code.text = lines.join("\n");
    code.width = std::clamp(code.width, 60.0, 520.0) + 18;
    code.height =
        metrics.lineSpacing() * static_cast<double>(lines.size()) + 10;
    code.mono = true;
    row.push_back(code);
  } else {
    const std::string phrase = Text(s, "phrase");
    row = Sentence(phrase.empty() ? Text(s, "words") : phrase, s, pointer);
  }
  const QRectF rect(x, y, RowWidth(row) + 2 * kSide, RowHeight(row) + 12);
  items_.push_back(
      {.path = Tabbed(rect, false,
                      note || keep || Text(s, "shape") == "cap" ? -1 : 18),
       .fill = fill,
       .pen = note ? c.note_ink : QColor(Qt::transparent),
       .dashed = note,
       .line = LineOf(s)});
  heads_.push_back({rect, pointer, LineOf(s), keep, false});
  if (block == "cpp") {
    const QRectF code(x + kSide + row[0].width + kGap,
                      rect.center().y() - row[1].height / 2, row[1].width,
                      row[1].height);
    Item paper;
    paper.path.addRoundedRect(code, 5, 5);
    paper.fill = QColor(0, 0, 0, 90);
    paper.pen = Qt::transparent;
    items_.push_back(paper);
    items_.push_back({.pen = Qt::white,
                      .text = row[1].text,
                      .rect = code.adjusted(9, 5, -9, -5),
                      .mono = true});
    slots_.push_back(
        {code, pointer + "/lines", row[1].text.toStdString(), true, true});
    row.pop_back();
  }
  DrawRow(row, x + kSide, rect.center().y(),
          note ? c.note_ink : QColor(Qt::white));
  if (note) {
    slots_.push_back({rect, pointer + "/text", Text(s, "text"), false, false});
  }
  double right = rect.right();
  if (const std::string aside = Text(s, "note"); !aside.empty()) {
    const Node words = Word(Q("— " + aside));
    items_.push_back(
        {.pen = c.muted,
         .text = words.text,
         .rect = QRectF(right + 10, rect.top(), words.width, rect.height())});
    right += 10 + words.width;
  }
  Reach(right, rect.bottom() + 4);
  return rect.bottom();
}

void BlockArt::LayBlocks(const Value& blocks) {
  *this = {};
  double y = 0;
  const Value* hooks = blocks.Find("hooks");
  for (size_t i = 0; hooks != nullptr && i < hooks->items.size(); ++i) {
    const Value& top = hooks->items[i];
    y = Statement(top, "/hooks/" + std::to_string(i), 0, y) +
        (Text(top, "block") == "keep" ? 10 : 24);
  }
}

void BlockArt::LayOne(const Value& block) {
  *this = {};
  const std::string shape = Text(block, "shape");
  if (shape == "reporter" || shape == "boolean") {
    const Node n = ValueNode(block, "");
    DrawNode(n, 0, n.height / 2, Qt::white);
    Reach(n.width, n.height);
  } else {
    Statement(block, "", 0, 0);
  }
}

void BlockArt::Paint(QPainter& painter, int chosen,
                     const std::set<int>& bad) const {
  const qtui::Colors& c = qtui::Current();
  painter.setRenderHint(QPainter::Antialiasing);
  const QFont words = WordFont();
  const QFont code = qtui::MonospaceFont(9);
  for (const Item& item : items_) {
    if (item.path.isEmpty()) {
      painter.setFont(item.mono ? code : words);
      painter.setPen(item.pen);
      painter.drawText(item.rect,
                       item.mono ? Qt::AlignLeft | Qt::AlignTop
                                 : Qt::AlignLeft | Qt::AlignVCenter,
                       item.text);
      continue;
    }
    painter.setBrush(item.fill.isValid() ? QBrush(item.fill) : Qt::NoBrush);
    painter.setPen(
        QPen(item.pen, 1, item.dashed ? Qt::DashLine : Qt::SolidLine));
    painter.drawPath(item.path);
    const bool wrong = bad.contains(item.line);
    if (item.line > 0 && (item.line == chosen || wrong)) {
      painter.setBrush(Qt::NoBrush);
      painter.setPen(QPen(wrong ? c.error : c.text, 2));
      painter.drawPath(item.path);
    }
  }
}

}  // namespace gps::ui
