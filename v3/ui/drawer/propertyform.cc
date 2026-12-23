// propertyform.cc – see propertyform.h.
// SPDX-License-Identifier: MIT
#include "ui/drawer/propertyform.h"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <QCheckBox>
#include <QComboBox>
#include <QFont>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayoutItem>
#include <QLineEdit>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QString>
#include <QStringList>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include <Qt>

#include "model/catalog/catalog.h"
#include "qtui/theme.h"

namespace gps::ui {
namespace {

QString Q(const std::string& text) { return QString::fromStdString(text); }

bool IsText(const model::PropertyInfo& p) {
  return p.kind != "object" && p.kind != "boxed" && p.kind != "pointer";
}

// A parameter's row: a line, its template's value when empty.
model::PropertyInfo Parameter(const std::string& name) {
  model::PropertyInfo p;
  p.name = name;
  p.kind = "string";
  p.writable = true;
  p.default_value = "the template's";
  return p;
}

}  // namespace

PropertyForm::PropertyForm(QWidget* parent)
    : QWidget(parent),
      title_(new QLabel),
      subtitle_(new QLabel),
      rows_(new QWidget),
      form_(new QFormLayout(rows_)),
      filter_(new QWidget),
      search_(new QLineEdit),
      changed_(new QToolButton),
      none_(new QLabel("No property like that")) {
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  QFont bold = qtui::UiFont(11);
  bold.setBold(true);
  title_->setFont(bold);
  subtitle_->setForegroundRole(QPalette::PlaceholderText);  // muted
  for (QLabel* l : {title_, subtitle_}) {
    l->setWordWrap(true);  // a long name does not widen the pane
    l->setMinimumWidth(0);
  }
  // Narrow: a value goes under its name, never off the side.
  form_->setRowWrapPolicy(QFormLayout::WrapLongRows);
  form_->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
  layout->addWidget(title_);
  layout->addWidget(subtitle_);
  auto* line = new QHBoxLayout(filter_);
  line->setContentsMargins(0, 4, 0, 4);
  search_->setObjectName("PropertySearch");
  search_->setPlaceholderText("Search properties");
  search_->setClearButtonEnabled(true);
  changed_->setObjectName("FilterToggle");
  changed_->setText("Changed");
  changed_->setToolTip("Only those that are not at their default");
  changed_->setCheckable(true);
  line->addWidget(search_, 1);
  line->addWidget(changed_);
  layout->addWidget(filter_);
  layout->addWidget(none_);
  connect(search_, &QLineEdit::textChanged, this, [this] { Sift(); });
  connect(changed_, &QToolButton::toggled, this, [this] { Sift(); });
  auto* scroll = new QScrollArea;
  scroll->setWidgetResizable(true);
  scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  scroll->setFrameShape(QFrame::NoFrame);
  scroll->setWidget(rows_);
  layout->addWidget(scroll, 1);
  ShowNothing();
}

PropertyForm::~PropertyForm() = default;

void PropertyForm::ShowNothing(const Values& parameters) {
  Start("Nothing selected", "Select an element, a template or a link");
  if (parameters.empty()) return;
  auto* head = new QLabel(
      "This pipeline's parameters: set from outside, when it runs or is used "
      "as a template");
  head->setWordWrap(true);
  form_->addRow(head);
  for (const auto& [name, target] : parameters) {
    auto* row = new QWidget;
    auto* line = new QHBoxLayout(row);
    line->setContentsMargins(0, 0, 0, 0);
    auto* text = new QLabel(Q(target));
    text->setWordWrap(true);
    line->addWidget(text, 1);
    auto* remove = new QToolButton;
    remove->setObjectName(Q("remove:" + name));
    remove->setText("✕");
    remove->setToolTip("No longer set from outside; the value stays");
    connect(remove, &QToolButton::clicked, this,
            [this, parameter = name] { emit ParameterUnwanted(parameter); });
    line->addWidget(remove);
    form_->addRow(new QLabel(Q(name)), row);
  }
}

void PropertyForm::ShowSeveral(int boxes) {
  Start(std::to_string(boxes) + " elements selected",
        "Drag one to move them all");
}

void PropertyForm::ShowElement(const std::string& name,
                               const model::FactoryInfo& info,
                               const Values& values, const Values& outside) {
  Start(name, info.entry.factory);
  const Tell tell = [this](const std::string& p,
                           const std::optional<std::string>& v) {
    emit Changed(p, v);
  };
  for (const model::PropertyInfo& p : info.properties) {
    if (p.writable && IsText(p)) AddRow(p, values, tell, &outside);
  }
  Sift();
}

void PropertyForm::ShowTemplate(const std::string& name,
                                const std::string& template_name,
                                const std::vector<std::string>& parameters,
                                const Values& values, const Values& outside) {
  Start(name, "template " + template_name);
  const Tell tell = [this](const std::string& p,
                           const std::optional<std::string>& v) {
    emit Changed(p, v);
  };
  for (const std::string& p : parameters) {
    AddRow(Parameter(p), values, tell, &outside);
  }
  Sift();
}

void PropertyForm::ShowLink(
    const std::string& title, const std::string& caps,
    const std::vector<model::PropertyInfo>& sink_pad, const Values& values,
    const std::vector<std::pair<std::string, std::string>>& flowed) {
  Start(title, "link");
  model::PropertyInfo caps_row;
  caps_row.name = "caps";
  caps_row.kind = "caps";
  caps_row.default_value = "any";
  AddRow(caps_row, caps.empty() ? Values{} : Values{{"caps", caps}},
         [this](const std::string&, const std::optional<std::string>& v) {
           emit CapsChanged(v.value_or(""));
         });
  const Tell tell = [this](const std::string& p,
                           const std::optional<std::string>& v) {
    emit SinkPadChanged(p, v);
  };
  for (const model::PropertyInfo& p : sink_pad) {
    if (p.writable && IsText(p)) AddRow(p, values, tell);
  }
  if (flowed.empty()) return;
  auto* head = new QLabel("What flowed here when it was last checked");
  head->setWordWrap(true);
  head->setForegroundRole(QPalette::PlaceholderText);
  form_->addRow(head);
  for (const auto& [what, value] : flowed) {
    auto* text = new QLabel(Q(value));
    text->setObjectName(Q("flowed:" + what));
    text->setWordWrap(true);
    text->setTextInteractionFlags(Qt::TextSelectableByMouse);
    form_->addRow(new QLabel(Q(what)), text);
  }
}

void PropertyForm::Start(const std::string& title,
                         const std::string& subtitle) {
  if (title_->text() != Q(title)) {  // another one: all of it is shown
    const QSignalBlocker quiet(search_);
    const QSignalBlocker still(changed_);
    search_->clear();
    changed_->setChecked(false);
  }
  title_->setText(Q(title));
  subtitle_->setText(Q(subtitle));
  found_.clear();
  filter_->hide();  // shown again by those that have many rows
  none_->hide();
  // Later, not now: the window shows anew while a row's editor tells it of a
  // change, and that editor must outlive its own signal.
  while (form_->rowCount() > 0) {
    const QFormLayout::TakeRowResult taken = form_->takeRow(0);
    for (QLayoutItem* item : {taken.labelItem, taken.fieldItem}) {
      if (item && item->widget()) {
        item->widget()->hide();
        item->widget()->deleteLater();
      }
      delete item;
    }
  }
}

void PropertyForm::Sift() {
  const QStringList words =
      search_->text().split(' ', Qt::SkipEmptyParts);  // all of them
  int shown = 0;
  for (const Row& row : found_) {
    const bool fits = (row.set || !changed_->isChecked()) &&
                      std::ranges::all_of(words, [&row](const QString& word) {
                        return row.text.contains(word, Qt::CaseInsensitive);
                      });
    form_->setRowVisible(row.field, fits);
    if (fits) ++shown;
  }
  filter_->setVisible(!found_.empty());
  none_->setVisible(!found_.empty() && shown == 0);
}

void PropertyForm::AddRow(const model::PropertyInfo& property,
                          const Values& values, const Tell& tell,
                          const Values* outside) {
  const auto it = values.find(property.name);
  const std::optional<std::string> value =
      it == values.end() ? std::nullopt : std::optional(it->second);
  const std::string name = property.name;
  auto* row = new QWidget;
  auto* line = new QHBoxLayout(row);
  line->setContentsMargins(0, 0, 0, 0);
  QWidget* editor = nullptr;
  if (property.kind == "boolean") {
    auto* box = new QCheckBox;
    box->setChecked(value.value_or(property.default_value) == "true");
    connect(box, &QCheckBox::toggled, this,
            [tell, name](bool on) { tell(name, on ? "true" : "false"); });
    editor = box;
  } else if (property.kind == "enum") {
    auto* list = new QComboBox;
    list->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    list->setMinimumContentsLength(6);  // not its longest value's width
    for (const model::EnumValue& e : property.enum_values) {
      list->addItem(Q(e.nick), Q(e.nick));
    }
    list->setCurrentIndex(
        list->findData(Q(value.value_or(property.default_value))));
    connect(list, &QComboBox::activated, this, [tell, name, list](int i) {
      tell(name, list->itemData(i).toString().toStdString());
    });
    editor = list;
  } else {
    auto* text = new QLineEdit(Q(value.value_or("")));
    text->setPlaceholderText(Q(property.default_value));
    connect(text, &QLineEdit::editingFinished, this, [tell, name, text] {
      const std::string now = text->text().trimmed().toStdString();
      tell(name, now.empty() ? std::nullopt : std::optional(now));
    });
    editor = text;
  }
  editor->setObjectName(Q(name));
  editor->setMinimumWidth(48);
  editor->setToolTip(Q(property.blurb));
  line->addWidget(editor, 1);
  auto* reset = new QToolButton;
  reset->setObjectName(Q("reset:" + name));
  reset->setText("↺");
  reset->setToolTip("Back to the default");
  reset->setEnabled(value.has_value());
  connect(reset, &QToolButton::clicked, this,
          [tell, name] { tell(name, std::nullopt); });
  line->addWidget(reset);
  std::string shown = name;
  if (outside != nullptr) {
    const auto as = outside->find(name);
    const std::string parameter = as == outside->end() ? "" : as->second;
    auto* out = new QToolButton;
    out->setObjectName(Q("outside:" + name));
    out->setText("↗");
    out->setCheckable(true);
    out->setChecked(!parameter.empty());
    out->setToolTip(
        parameter.empty()
            ? "Let it be set from outside: when the pipeline is run "
              "(gps-run <file> name=value) or used as a template"
            : Q("Set from outside as \"" + parameter +
                "\". Press to take that back"));
    connect(out, &QToolButton::clicked, this, [this, out, name, parameter] {
      out->setChecked(!parameter.empty());  // until the document says so
      if (parameter.empty()) {
        emit ParameterWanted(name);
      } else {
        emit ParameterUnwanted(parameter);
      }
    });
    line->addWidget(out);
    if (!parameter.empty() && parameter != name) shown += "\n↗ " + parameter;
    found_.push_back({row, Q(name + " " + property.blurb + " " + parameter),
                      value.has_value() || !parameter.empty()});
  }
  auto* label = new QLabel(Q(shown));
  label->setToolTip(
      Q(property.blurb.empty() ? name : name + "\n" + property.blurb));
  if (value) {
    QFont bold = label->font();
    bold.setBold(true);  // set, not the default
    label->setFont(bold);
  }
  form_->addRow(label, row);
}

}  // namespace gps::ui
