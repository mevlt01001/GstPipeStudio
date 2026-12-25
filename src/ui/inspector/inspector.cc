// inspector.cc – see inspector.h.
// SPDX-License-Identifier: MIT
#include "ui/inspector/inspector.h"

#include <algorithm>
#include <cctype>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <QCoreApplication>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPaintEvent>
#include <QPainter>
#include <QRectF>
#include <QScrollArea>
#include <QShowEvent>
#include <QString>
#include <QStringList>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include <Qt>

#include "doc/view/view.h"
#include "model/capswords/capswords.h"
#include "model/catalog/catalog.h"
#include "model/everyday/everyday.h"
#include "model/kind/kind.h"
#include "qtui/icons.h"
#include "qtui/searchfield.h"
#include "ui/inspector/field.h"
#include "ui/look/look.h"

namespace gps::ui {
namespace {

constexpr int kSide = 14;
constexpr int kBadge = 30;
constexpr int kHeadHeight = 57;  // over the line
constexpr int kBetweenRows = 12;

QString Q(const std::string& text) { return QString::fromStdString(text); }

bool IsText(const model::PropertyInfo& p) {
  return p.kind != "object" && p.kind != "boxed" && p.kind != "pointer";
}

std::vector<model::PropertyInfo> Editable(
    const std::vector<model::PropertyInfo>& all) {
  std::vector<model::PropertyInfo> some;
  for (const model::PropertyInfo& p : all) {
    if (p.writable && IsText(p)) some.push_back(p);
  }
  return some;
}

// A parameter's row: a line, its template's value when empty.
model::PropertyInfo Parameter(const std::string& name) {
  model::PropertyInfo p;
  p.name = name;
  p.kind = "string";
  p.writable = true;
  p.default_value = "as in the template";
  return p;
}

model::PropertyInfo CapsRow() {
  model::PropertyInfo p;
  p.name = "caps";
  p.kind = "caps";
  p.default_value = "any";
  p.blurb =
      "Only this format may pass, as in video/x-raw,width=640. Empty: any.";
  return p;
}

// "videoscale · another size"
std::string WhatItIs(const model::FactoryEntry& factory) {
  std::string words = model::WhatItDoes(factory);
  if (words.empty()) return factory.factory;
  if (words.size() > 1 && std::islower(static_cast<unsigned char>(words[1]))) {
    words[0] = static_cast<char>(
        std::tolower(static_cast<unsigned char>(words[0])));  // not "RTSP …"
  }
  return factory.factory + " · " + words;
}

std::vector<std::string> NamesOf(const std::vector<model::PropertyInfo>& all) {
  std::vector<std::string> names;
  names.reserve(all.size());
  for (const model::PropertyInfo& p : all) names.push_back(p.name);
  return names;
}

}  // namespace

Inspector::Inspector(QWidget* parent)
    : QFrame(parent),
      look_(LookOf(model::Kind::kFilter)),
      title_(new QLabel),
      what_(new QLabel),
      open_(new QToolButton),
      running_(new QLabel("Stop the run to change it.")),
      search_(new qtui::SearchField("Find a property")),
      changed_(new QToolButton),
      none_(new QLabel("No property like that.")),
      scroll_(new QScrollArea) {
  setObjectName("Inspector");
  title_->setObjectName("InspectorTitle");
  what_->setObjectName("Muted");
  for (QLabel* l : {title_, what_}) {
    l->setTextFormat(Qt::PlainText);
    l->setWordWrap(true);  // a long name does not widen it
    l->setMinimumWidth(0);
  }
  auto* close = new QToolButton;
  close->setObjectName("FieldButton");
  close->setIcon(qtui::IconOf(qtui::Icon::kClose, qtui::Ink::kMuted));
  close->setToolTip("Close (Esc)");
  close->setAccessibleName("Close");
  connect(close, &QToolButton::clicked, this, [this] { emit CloseWanted(); });
  open_->setObjectName("LinkButton");
  open_->setText("Open");
  open_->setToolTip("The template itself, in a tab");
  open_->setCursor(Qt::PointingHandCursor);
  connect(open_, &QToolButton::clicked, this, [this] { emit OpenWanted(); });
  auto* names = new QVBoxLayout;
  names->setSpacing(0);
  names->addStretch();
  names->addWidget(title_);
  names->addWidget(what_);
  names->addStretch();
  auto* head = new QHBoxLayout;
  head->setContentsMargins(kSide + kBadge + 10, 8, 10, 8);
  head->setSpacing(6);
  head->addStrut(kHeadHeight - 16);
  head->addLayout(names, 1);
  head->addWidget(open_);
  head->addWidget(close);
  auto* line = new QFrame;
  line->setObjectName("Line");
  line->setFixedHeight(1);

  search_->Line().setObjectName("PropertySearch");
  changed_->setObjectName("Changed");
  changed_->setCheckable(true);
  changed_->setToolTip("Show only those that are not at their default");
  search_->AddAtEnd(changed_);
  running_->setObjectName("Muted");
  none_->setObjectName("Hint");
  auto* top = new QVBoxLayout;
  top->setContentsMargins(kSide, 8, kSide, 4);
  top->setSpacing(6);
  top->addWidget(running_);
  top->addWidget(search_);
  top->addWidget(none_);
  running_->hide();
  connect(&search_->Line(), &QLineEdit::textChanged, this, [this] { Sift(); });
  connect(changed_, &QToolButton::toggled, this, [this] { Sift(); });

  scroll_->setWidgetResizable(true);
  scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(1, 1, 1, 6);
  layout->setSpacing(0);
  layout->addLayout(head);
  layout->addWidget(line);
  layout->addLayout(top);
  layout->addWidget(scroll_, 1);
  Begin("", "", look_, {});
}

Inspector::~Inspector() = default;

bool Inspector::Begin(const std::string& title, const std::string& what,
                      Look look, const std::vector<std::string>& names) {
  const bool same = rows_ != nullptr && title_->text() == Q(title) &&
                    what_->text() == Q(what) && names_ == names;
  if (same) return false;
  look_ = look;
  title_->setText(Q(title));
  what_->setText(Q(what));
  names_ = names;
  fields_.clear();
  open_->hide();
  search_->Line().clear();
  changed_->setChecked(false);
  if (QWidget* old = scroll_->takeWidget()) {
    // Later, not now: it is shown while a row tells it of a change, and that
    // row must outlive its own signal.
    old->hide();
    old->deleteLater();
  }
  rows_ = new QWidget;
  list_ = new QVBoxLayout(rows_);
  list_->setContentsMargins(kSide, 4, kSide, 8);
  list_->setSpacing(kBetweenRows);
  list_->addStretch(1);
  scroll_->setWidget(rows_);
  update();
  return true;
}

void Inspector::Add(const model::PropertyInfo& property, const Tell& tell,
                    bool outside) {
  auto* field = new Field(property, outside);
  field->SetCanEdit(can_edit_);
  const std::string& name = field->name();
  connect(field, &Field::Told, this,
          [tell, name](const std::optional<std::string>& value) {
            tell(name, value);
          });
  connect(field, &Field::OutsideWanted, this,
          [this, name] { emit ParameterWanted(name); });
  connect(field, &Field::OutsideUnwanted, this,
          [this](const std::string& p) { emit ParameterUnwanted(p); });
  fields_.push_back(field);
  list_->insertWidget(list_->count() - 1, field);
}

void Inspector::AddWords(const std::string& text) {
  auto* words = new QLabel(Q(text));
  words->setObjectName("Muted");
  words->setWordWrap(true);
  list_->insertWidget(list_->count() - 1, words);
}

void Inspector::AddTold(const std::string& name, const std::string& value) {
  auto* row = new QWidget;
  auto* line = new QHBoxLayout(row);
  line->setContentsMargins(0, 0, 0, 0);
  auto* what = new QLabel(Q(name));
  what->setObjectName("Muted");
  auto* text = new QLabel(Q(value));
  text->setObjectName(Q("flowed:" + name));
  text->setWordWrap(true);
  text->setTextInteractionFlags(Qt::TextSelectableByMouse);
  line->addWidget(what, 2, Qt::AlignTop);
  line->addWidget(text, 3);
  list_->insertWidget(list_->count() - 1, row);
}

void Inspector::ShowValues(const doc::Values& values,
                           const doc::Values& outside) {
  const auto of = [](const doc::Values& all, const std::string& name) {
    const auto it = all.find(name);
    return it == all.end() ? std::nullopt : std::optional(it->second);
  };
  for (Field* field : fields_) {
    field->Show(of(values, field->name()),
                of(outside, field->name()).value_or(""));
  }
  const auto count = std::ranges::count_if(
      fields_, [](const Field* f) { return f->Changed(); });
  changed_->setText(QString("%1 changed").arg(count));
  if (count == 0) changed_->setChecked(false);
  changed_->setVisible(count > 0);
  Sift();
}

void Inspector::Sift() {
  const QStringList words =
      search_->Line().text().split(' ', Qt::SkipEmptyParts);  // all of them
  int shown = 0;
  for (Field* field : fields_) {
    const bool fits =
        (field->Changed() || !changed_->isChecked()) && field->Fits(words);
    field->setVisible(fits);
    if (fits) ++shown;
  }
  search_->setVisible(fields_.size() > 1);
  none_->setVisible(!fields_.empty() && shown == 0);
  GiveRoom();
}

void Inspector::GiveRoom() {
  QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
}

void Inspector::showEvent(QShowEvent* event) {
  QFrame::showEvent(event);
  GiveRoom();
}

bool Inspector::Show(const doc::Shown& shown) {
  const Tell change = [this](const std::string& p,
                             const std::optional<std::string>& v) {
    emit Changed(p, v);
  };
  if (const auto* e = std::get_if<doc::ElementView>(&shown)) {
    const std::vector<model::PropertyInfo> all = Editable(e->info.properties);
    if (Begin(e->name, WhatItIs(e->info.entry), LookOf(e->kind),
              NamesOf(all))) {
      for (const model::PropertyInfo& p : all) Add(p, change, true);
      if (all.empty()) AddWords("It has nothing to set.");
    }
    ShowValues(e->values, e->outside);
    return true;
  }
  if (const auto* u = std::get_if<doc::UnknownView>(&shown)) {
    std::vector<std::string> told;
    for (const auto& [name, value] : u->values) {
      told.push_back(name);
      told.push_back(value);
    }
    if (Begin(u->name, u->factory + ", not installed here",
              {qtui::Icon::kWarning, qtui::Ink::kWarning}, told)) {
      for (const auto& [name, value] : u->values) AddTold(name, value);
      AddWords(
          "It can be changed once its element is installed. Help > What Is "
          "Missing Here? tells how.");
    }
    ShowValues({}, {});
    return true;
  }
  if (const auto* r = std::get_if<doc::ReferenceView>(&shown)) {
    if (Begin(r->id, "the template " + r->template_name,
              LookOf(model::Kind::kTemplate), r->parameters)) {
      open_->show();
      for (const std::string& p : r->parameters) {
        Add(Parameter(p), change, true);
      }
      if (r->parameters.empty()) {
        AddWords(
            "It has nothing to set. In the template, let a property be set "
            "from outside, and it is here.");
      }
    }
    ShowValues(r->values, r->outside);
    return true;
  }
  if (const auto* l = std::get_if<doc::LinkView>(&shown)) {
    const std::vector<model::PropertyInfo> pad = Editable(l->sink_pad);
    std::vector<std::string> names = NamesOf(pad);
    names.push_back(l->flowed);  // told below them: another one, all anew
    if (Begin(l->title, "a link", {qtui::Icon::kRight, qtui::Ink::kMuted},
              names)) {
      Add(
          CapsRow(),
          [this](const std::string&, const std::optional<std::string>& v) {
            emit CapsChanged(v.value_or(""));
          },
          false);
      const Tell on_pad = [this](const std::string& p,
                                 const std::optional<std::string>& v) {
        emit SinkPadChanged(p, v);
      };
      for (const model::PropertyInfo& p : pad) Add(p, on_pad, false);
      const auto flowed = model::WordsOf(l->flowed).all;
      if (!flowed.empty()) {
        AddWords("What flowed here when it was last checked:");
      }
      for (const auto& [name, value] : flowed) AddTold(name, value);
    }
    doc::Values values = l->values;
    if (!l->caps.empty()) values["caps"] = l->caps;
    ShowValues(values, {});
    return true;
  }
  return false;
}

void Inspector::ShowOutside(const doc::Values& parameters) {
  std::vector<std::string> names;
  for (const auto& [name, target] : parameters) {
    names.push_back(name + " " + target);
  }
  if (!Begin("Set from outside", "when it is run, or used as a template",
             {qtui::Icon::kOutside, qtui::Ink::kAccent}, names)) {
    return;
  }
  if (parameters.empty()) {
    AddWords(
        "Nothing yet. Select an element, rest the mouse on a property, and "
        "press the arrow beside its name.");
  }
  for (const auto& [name, target] : parameters) {
    auto* row = new QWidget;
    auto* line = new QHBoxLayout(row);
    line->setContentsMargins(0, 0, 0, 0);
    auto* words = new QVBoxLayout;
    words->setSpacing(0);
    words->addWidget(new QLabel(Q(name)));
    auto* sets = new QLabel("sets " + Q(target));
    sets->setObjectName("Muted");
    sets->setWordWrap(true);
    words->addWidget(sets);
    line->addLayout(words, 1);
    auto* remove = new QToolButton;
    remove->setObjectName(Q("remove:" + name));
    remove->setProperty("class", "FieldButton");
    remove->setIcon(qtui::IconOf(qtui::Icon::kClose, qtui::Ink::kMuted));
    remove->setToolTip("No longer set from outside; the value stays");
    remove->setEnabled(can_edit_);
    connect(remove, &QToolButton::clicked, this,
            [this, parameter = name] { emit ParameterUnwanted(parameter); });
    line->addWidget(remove, 0, Qt::AlignTop);
    list_->insertWidget(list_->count() - 1, row);
  }
  ShowValues({}, {});
}

void Inspector::SetCanEdit(bool can) {
  if (can == can_edit_) return;
  can_edit_ = can;
  for (Field* field : fields_) field->SetCanEdit(can);
  running_->setVisible(!can);
}

void Inspector::paintEvent(QPaintEvent* event) {
  QFrame::paintEvent(event);
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  DrawBadge(p, look_.icon, look_.ink,
            QRectF(kSide, (kHeadHeight - kBadge) / 2.0, kBadge, kBadge));
}

void Inspector::keyPressEvent(QKeyEvent* event) {
  if (event->key() == Qt::Key_Escape) {
    emit CloseWanted();
    return;
  }
  QFrame::keyPressEvent(event);
}

}  // namespace gps::ui
