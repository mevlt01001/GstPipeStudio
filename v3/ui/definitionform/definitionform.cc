// definitionform.cc – see definitionform.h.
// SPDX-License-Identifier: MIT
#include "ui/definitionform/definitionform.h"

#include <cstddef>
#include <string>
#include <vector>

#include <QComboBox>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayoutItem>
#include <QLineEdit>
#include <QScrollArea>
#include <QString>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include <Qt>

#include "forge/spec/spec.h"

namespace gps::ui {
namespace {

QString Q(const std::string& text) { return QString::fromStdString(text); }
std::string S(const QLineEdit* edit) {
  return edit->text().trimmed().toStdString();
}

QLabel* Title(const char* text) {
  auto* title = new QLabel(text);
  title->setObjectName("PaneTitle");
  return title;
}

QToolButton* Button(const char* text, const char* name) {
  auto* b = new QToolButton;
  b->setText(text);
  b->setObjectName(name);
  b->setCursor(Qt::PointingHandCursor);
  return b;
}

// In the order of the enumeration.
template <class E>
QComboBox* Choices(E now, const std::vector<QString>& words) {
  auto* box = new QComboBox;
  for (const QString& w : words) box->addItem(w);
  box->setCurrentIndex(static_cast<int>(now));
  // A wheel over the form scrolls it, never changes a choice on the way.
  box->setFocusPolicy(Qt::StrongFocus);
  box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  return box;
}

const std::vector<QString>& CapsWords() {
  static const std::vector<QString> kWords{
      "Video frames",  "NVIDIA video frames (GPU)", "Audio samples",
      "A byte stream", "Caps of your own",          "Anything"};
  return kWords;
}
const std::vector<QString>& TypeWords() {
  static const std::vector<QString> kWords{
      "yes or no",        "whole number",
      "whole number ≥ 0", "large whole number",
      "large number ≥ 0", "number with a point",
      "precise number",   "text"};
  return kWords;
}

void Clear(QVBoxLayout* box) {
  while (QLayoutItem* item = box->takeAt(0)) {
    if (item->widget() != nullptr) {
      item->widget()->hide();
      item->widget()->deleteLater();
    }
    delete item;
  }
}

}  // namespace

DefinitionForm::DefinitionForm(QWidget* parent)
    : QWidget(parent),
      name_(new QLineEdit),
      description_(new QLineEdit),
      author_(new QLineEdit),
      klass_(new QLineEdit),
      ports_box_(new QVBoxLayout),
      properties_box_(new QVBoxLayout),
      error_(new QLabel) {
  name_->setObjectName("DefinitionName");
  description_->setObjectName("DefinitionDescription");
  author_->setObjectName("DefinitionAuthor");
  klass_->setObjectName("DefinitionClass");
  author_->setPlaceholderText("Your name <you@example.com>");
  description_->setPlaceholderText("What it does, in a sentence");
  klass_->setPlaceholderText("Found from its pads");
  klass_->setToolTip(
      "Where lists show it, as GStreamer's own elements say it: "
      "Filter/Effect/Video");
  error_->setObjectName("FormError");
  error_->setWordWrap(true);
  error_->hide();

  auto* page = new QWidget;
  auto* column = new QVBoxLayout(page);
  column->setContentsMargins(0, 0, 8, 0);
  auto* who = new QFormLayout;
  who->setRowWrapPolicy(QFormLayout::WrapAllRows);
  who->addRow("Name", name_);
  who->addRow("What it does", description_);
  who->addRow("Author", author_);
  who->addRow("Class", klass_);
  column->addLayout(who);
  column->addSpacing(10);
  column->addWidget(Title("WHAT GOES IN AND OUT"));
  column->addLayout(ports_box_);
  column->addSpacing(10);
  column->addWidget(Title("PROPERTIES"));
  auto* what = new QLabel(
      "What a user of the element can set. Your blocks and script read each "
      "by its name.");
  what->setObjectName("Hint");
  what->setWordWrap(true);
  column->addWidget(what);
  column->addLayout(properties_box_);
  auto* add = Button("+ Add a property", "LinkButton");
  add->setAccessibleName("Add a property");
  column->addWidget(add);
  column->addStretch();
  auto* scroll = new QScrollArea;
  scroll->setWidgetResizable(true);
  scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  scroll->setWidget(page);

  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->addWidget(scroll, 1);
  layout->addWidget(error_);
  auto* buttons = new QHBoxLayout;
  auto* apply = Button("Apply", "Primary");
  auto* leave = Button("Cancel", "BarButton");
  buttons->addWidget(apply);
  buttons->addWidget(leave);
  buttons->addStretch();
  layout->addLayout(buttons);

  connect(add, &QToolButton::clicked, this, [this] {
    forge::Property p;
    p.name = "amount";
    for (int n = 2;; ++n) {  // a name of its own
      bool taken = false;
      for (const PropertyRow& r : properties_) {
        taken = taken || S(r.name) == p.name;
      }
      if (!taken) break;
      p.name = "amount" + std::to_string(n);
    }
    p.default_value = "0";
    p.min = "0";
    p.max = "255";
    AddProperty(p);
    properties_.back().name->setFocus();
    properties_.back().name->selectAll();
  });
  connect(apply, &QToolButton::clicked, this, [this] { emit Applied(); });
  connect(leave, &QToolButton::clicked, this, [this] { emit Left(); });
}

DefinitionForm::~DefinitionForm() = default;

void DefinitionForm::Show(const forge::Spec& spec) {
  spec_ = spec;
  name_->setText(Q(spec.long_name));
  description_->setText(Q(spec.description));
  author_->setText(Q(spec.author));
  klass_->setText(Q(spec.klass));
  ShowError("");
  Clear(ports_box_);
  ports_.clear();
  for (const forge::Port& p : spec.ports) {
    auto* row = new QWidget;
    auto* form = new QFormLayout(row);
    form->setContentsMargins(0, 0, 0, 0);
    form->setRowWrapPolicy(QFormLayout::WrapAllRows);
    PortRow made{Choices(p.caps, CapsWords()), new QLineEdit(Q(p.caps_detail))};
    made.detail->setPlaceholderText("Any format, or: RGBA,NV12");
    made.detail->setToolTip(
        "The formats it takes, comma between; of your own caps, all of them");
    made.caps->setAccessibleName(Q(p.name + " carries"));
    made.detail->setAccessibleName(Q(p.name + " formats"));
    form->addRow(
        Q(p.name +
          (p.direction == forge::Direction::kSink ? " (in)" : " (out)")),
        made.caps);
    form->addRow(made.detail);
    ports_.push_back(made);
    ports_box_->addWidget(row);
  }
  Clear(properties_box_);
  properties_.clear();
  for (const forge::Property& p : spec.properties) AddProperty(p);
}

void DefinitionForm::AddProperty(const forge::Property& p) {
  auto* card = new QFrame;
  card->setObjectName("PropertyCard");
  PropertyRow row{card,
                  new QLineEdit(Q(p.name)),
                  new QLineEdit(Q(p.blurb)),
                  new QLineEdit(Q(p.default_value)),
                  new QLineEdit(Q(p.min)),
                  new QLineEdit(Q(p.max)),
                  Choices(p.type, TypeWords()),
                  p};
  row.name->setAccessibleName("Property name");
  row.blurb->setPlaceholderText("What it changes");
  row.initial->setPlaceholderText("At first");
  row.min->setPlaceholderText("Least");
  row.max->setPlaceholderText("Most");
  auto* grid = new QGridLayout(card);
  grid->setContentsMargins(8, 8, 8, 8);
  auto* remove = Button("×", "TabClose");
  remove->setToolTip("Remove this property");
  grid->addWidget(row.name, 0, 0, 1, 2);
  grid->addWidget(remove, 0, 2);
  grid->addWidget(row.type, 1, 0, 1, 3);
  grid->addWidget(row.initial, 2, 0);
  grid->addWidget(row.min, 2, 1);
  grid->addWidget(row.max, 2, 2);
  grid->addWidget(row.blurb, 3, 0, 1, 3);
  properties_box_->addWidget(card);
  properties_.push_back(row);
  Limits(row);
  connect(row.type, &QComboBox::currentIndexChanged, this,
          [this, row] { Limits(row); });
  connect(remove, &QToolButton::clicked, this, [this, card] {
    std::erase_if(properties_,
                  [card](const PropertyRow& r) { return r.card == card; });
    card->hide();
    card->deleteLater();
  });
}

void DefinitionForm::Limits(const PropertyRow& row) {
  const auto type = static_cast<forge::PropertyType>(row.type->currentIndex());
  const bool number = type != forge::PropertyType::kBool &&
                      type != forge::PropertyType::kString;
  row.min->setVisible(number);
  row.max->setVisible(number);
}

void DefinitionForm::ShowError(const std::string& why) {
  error_->setText(Q(why));
  error_->setVisible(!why.empty());
}

forge::Spec DefinitionForm::Filled() const {
  forge::Spec spec = spec_;
  spec.long_name = S(name_);
  spec.description = S(description_);
  spec.author = S(author_);
  spec.klass = S(klass_);
  for (std::size_t i = 0; i < ports_.size(); ++i) {
    spec.ports[i].caps =
        static_cast<forge::Caps>(ports_[i].caps->currentIndex());
    spec.ports[i].caps_detail = S(ports_[i].detail);
  }
  spec.properties.clear();
  for (const PropertyRow& r : properties_) {
    forge::Property p = r.was;
    p.name = S(r.name);
    p.blurb = S(r.blurb);
    p.type = static_cast<forge::PropertyType>(r.type->currentIndex());
    p.default_value = S(r.initial);
    const bool number = p.type != forge::PropertyType::kBool &&
                        p.type != forge::PropertyType::kString;
    p.min = number ? S(r.min) : "";
    p.max = number ? S(r.max) : "";
    spec.properties.push_back(p);
  }
  return spec;
}

}  // namespace gps::ui
