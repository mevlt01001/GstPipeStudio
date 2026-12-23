// partsview.cc – see partsview.h.
// SPDX-License-Identifier: MIT
#include "ui/elementstudio/partsview.h"

#include <algorithm>
#include <cstddef>
#include <map>
#include <string>
#include <vector>

#include <QFrame>
#include <QLabel>
#include <QPoint>
#include <QScrollBar>
#include <QString>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include <Qt>

#include "ui/codeview/codeview.h"
#include "wire/wire.h"

namespace gps::ui {
namespace {

QString Q(const std::string& text) { return QString::fromStdString(text); }

std::string Trimmed(std::string text) {  // a file's last newlines
  while (!text.empty() && text.back() == '\n') text.pop_back();
  return text;
}

}  // namespace

PartsView::PartsView(Look look, QWidget* parent)
    : QScrollArea(parent), look_(look) {
  setWidgetResizable(true);
  setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
}

PartsView::~PartsView() = default;

void PartsView::Make(const wire::ElementParts& parts) {
  rows_.clear();
  auto* page = new QWidget;
  column_ = new QVBoxLayout(page);
  const bool cards = look_ == Look::kCards;
  column_->setContentsMargins(16, 12, 16, 16);
  column_->setSpacing(cards ? 8 : 4);
  for (const auto& p : parts.parts) {
    Row row;
    row.name = p.name;
    row.hole = p.kind == "hole";
    row.frame = new QFrame;
    row.frame->setObjectName("Part");
    row.frame->setProperty("hole", row.hole);
    row.title = new QToolButton;
    row.title->setObjectName(row.hole ? "LinkButton" : "LockedPart");
    row.title->setCursor(Qt::PointingHandCursor);
    row.title->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    row.title->setText(Q(p.name + (row.hole ? "   ✎ yours" : "   locked")));
    row.title->setToolTip(Q(p.what));
    row.what = new QLabel(Q(p.what));
    row.what->setObjectName("PartWhat");
    row.what->setWordWrap(true);
    row.code = new CodeView(CodeView::Language::kCpp);
    row.code->SetGrows();
    row.code->setAccessibleName(Q("The C++ of " + p.name));
    if (!row.hole) row.code->SetDim();
    auto* layout = new QVBoxLayout(row.frame);
    layout->setContentsMargins(8, 4, 8, 6);
    layout->setSpacing(2);
    layout->addWidget(row.title);
    layout->addWidget(row.what);
    layout->addWidget(row.code);
    column_->addWidget(row.frame);
    row.what->setVisible(cards);  // in its frame: no window of its own
    SetOpen(row, !cards || p.name == "work" || parts.parts.size() == 1);
    connect(row.title, &QToolButton::clicked, this, [this, row] {
      SetOpen(row, !row.code->isVisibleTo(row.frame));
      if (row.hole) row.code->setFocus();
    });
    if (row.hole) {
      connect(row.code, &CodeView::Edited, this,
              [this, name = p.name] { emit HoleEdited(name); });
    }
    connect(row.code, &CodeView::LineChosen, this,
            [this, name = p.name](int line) { emit LineChosen(name, line); });
    rows_.push_back(row);
  }
  column_->addStretch();
  setWidget(page);
}

void PartsView::SetOpen(const Row& row, bool open) {
  row.code->setVisible(open);
  row.title->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
}

void PartsView::Show(const wire::ElementParts& parts, bool scripted) {
  bool same = parts.parts.size() == rows_.size();
  for (std::size_t i = 0; same && i < rows_.size(); ++i) {
    same = rows_[i].name == parts.parts[i].name;
  }
  if (!same) Make(parts);
  for (std::size_t i = 0; i < rows_.size(); ++i) {
    const auto& p = parts.parts[i];
    CodeView* code = rows_[i].code;
    code->setReadOnly(!rows_[i].hole || (p.name == "work" && scripted));
    code->SetFirstLine(p.first_line);
    if (Trimmed(code->Code()) != Trimmed(p.text)) {
      code->ShowCode(Trimmed(p.text));
    }
  }
}

const PartsView::Row* PartsView::Find(const std::string& part) const {
  const auto it = std::find_if(rows_.begin(), rows_.end(),
                               [&](const Row& r) { return r.name == part; });
  return it == rows_.end() ? nullptr : &*it;
}

void PartsView::Open(const std::string& part) {
  const Row* row = Find(part);
  if (row == nullptr) return;
  SetOpen(*row, true);
  widget()->layout()->activate();
  widget()->adjustSize();
  verticalScrollBar()->setValue(
      std::max(0, row->frame->mapTo(widget(), QPoint(0, 0)).y() - 12));
}

void PartsView::Light(const std::string& part, int first, int last) {
  for (const Row& r : rows_) {
    r.code->Light(r.name == part ? first : 0, r.name == part ? last : -1);
  }
}

void PartsView::SetMarks(
    const std::map<std::string, std::vector<CodeView::Mark>>& all) {
  for (const Row& r : rows_) {
    const auto it = all.find(r.name);
    r.code->SetMarks(it == all.end() ? std::vector<CodeView::Mark>{}
                                     : it->second);
  }
}

CodeView* PartsView::CodeOf(const std::string& part) const {
  const Row* row = Find(part);
  return row == nullptr ? nullptr : row->code;
}

CodeView* PartsView::Written() const {
  for (const Row& r : rows_) {
    if (r.hole && r.code->hasFocus()) return r.code;
  }
  return nullptr;
}

}  // namespace gps::ui
