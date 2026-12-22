// elementlist.cc – see elementlist.h.
// SPDX-License-Identifier: MIT
#include "ui/drawer/elementlist.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include <QAbstractItemView>
#include <QComboBox>
#include <QEvent>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMimeData>
#include <QString>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>
#include <QVariant>
#include <QWidget>
#include <Qt>

#include "model/catalog/catalog.h"
#include "model/factoryfilter/factoryfilter.h"
#include "qtui/dragged.h"
#include "qtui/rows.h"
#include "qtui/theme.h"

namespace gps::ui {
namespace {

constexpr int kNameRole = Qt::UserRole;          // the factory or template
constexpr int kTemplateRole = Qt::UserRole + 1;  // true: a template
constexpr int kIndexRole = Qt::UserRole + 2;     // a factory: its place

QString Q(std::string_view text) {
  return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

// The list, a row of which can be dragged onto the canvas.
class DragList : public QListWidget {
 public:
  DragList() {
    setDragEnabled(true);
    setDragDropMode(QAbstractItemView::DragOnly);
  }

 protected:
  QMimeData* mimeData(const QList<QListWidgetItem*>& items) const override {
    if (items.empty()) return nullptr;
    const QListWidgetItem* item = items.front();
    return qtui::ToMime({item->data(kNameRole).toString().toStdString(),
                         item->data(kTemplateRole).toBool()});
  }
};

template <typename Value>
QComboBox* Choices(const std::vector<model::Choice<Value>>& choices) {
  auto* box = new QComboBox;
  for (const auto& c : choices) {
    box->addItem(Q(c.label));
    box->setItemData(box->count() - 1, Q(c.what), Qt::ToolTipRole);
  }
  return box;
}

}  // namespace

ElementList::ElementList(QWidget* parent)
    : QWidget(parent),
      search_(new QLineEdit),
      filters_(new QToolButton),
      panel_(new QWidget),
      role_(Choices(model::RoleChoices())),
      pads_(Choices(model::PadsChoices())),
      domain_(Choices(model::DomainChoices())),
      count_(new QLabel),
      list_(new DragList) {
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(6);
  auto* top = new QHBoxLayout;
  top->setSpacing(4);
  search_->setPlaceholderText("Search elements");
  search_->setClearButtonEnabled(true);
  top->addWidget(search_, 1);
  filters_->setObjectName("FilterToggle");
  filters_->setText("Filter");
  filters_->setCheckable(true);
  filters_->setToolTip("Narrow the list by role, pads and domain");
  top->addWidget(filters_);
  layout->addLayout(top);

  panel_->setObjectName("FilterPanel");
  auto* form = new QFormLayout(panel_);
  form->setContentsMargins(0, 0, 0, 0);
  form->setSpacing(4);
  role_->setObjectName("FilterRole");
  pads_->setObjectName("FilterPads");
  domain_->setObjectName("FilterDomain");
  form->addRow("Role", role_);
  form->addRow("Pads", pads_);
  form->addRow("Domain", domain_);
  auto* clear = new QToolButton;
  clear->setObjectName("FilterClear");
  clear->setText("Clear filters");
  form->addRow("", clear);
  panel_->hide();
  layout->addWidget(panel_);
  count_->setObjectName("FilterCount");
  count_->setForegroundRole(QPalette::PlaceholderText);
  count_->hide();
  layout->addWidget(count_);

  qtui::UseRows(*list_);
  list_->setMouseTracking(true);
  list_->setUniformItemSizes(true);
  list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  layout->addWidget(list_, 1);

  connect(filters_, &QToolButton::toggled, panel_, &QWidget::setVisible);
  for (QComboBox* box : {role_, pads_, domain_}) {
    connect(box, &QComboBox::currentIndexChanged, this, [this] { Filter(); });
  }
  connect(clear, &QToolButton::clicked, this, [this] {
    Choose(model::RoleChoice::kAny, model::PadsChoice::kAny,
           model::DomainChoice::kAny);
  });
  connect(search_, &QLineEdit::textChanged, this, [this] { Filter(); });
  connect(search_, &QLineEdit::returnPressed, this, [this] {
    for (int i = 0; i < list_->count(); ++i) {  // the first one shown
      if (!list_->item(i)->isHidden()) {
        Add(list_->item(i));
        return;
      }
    }
  });
  connect(list_, &QListWidget::itemActivated, this,
          [this](QListWidgetItem* item) { Add(item); });
}

ElementList::~ElementList() = default;

void ElementList::changeEvent(QEvent* event) {
  QWidget::changeEvent(event);
  if (qtui::IsSchemeChange(*event)) list_->viewport()->update();
}

void ElementList::Show(const std::vector<model::FactoryEntry>& factories,
                       const std::vector<std::string>& templates) {
  factories_ = factories;
  list_->clear();
  for (const std::string& name : templates) {
    auto* item = qtui::MakeRow(
        {"template " + Q(name), "From the template library", true, false});
    item->setData(kNameRole, Q(name));
    item->setData(kTemplateRole, true);
    list_->addItem(item);  // the list owns it
  }
  for (std::size_t i = 0; i < factories_.size(); ++i) {
    const model::FactoryEntry& f = factories_[i];
    auto* item = qtui::MakeRow({Q(f.factory),
                                Q(f.long_name.empty() ? f.klass : f.long_name),
                                false, f.nvidia});
    item->setData(kNameRole, Q(f.factory));
    item->setData(kTemplateRole, false);
    item->setData(kIndexRole, static_cast<int>(i));
    item->setToolTip(Q(f.long_name + "\n" + f.klass +
                       (f.nvidia ? "\nNVIDIA" : "") +
                       "\nDrag it onto the canvas, or double-click"));
    list_->addItem(item);
  }
  Filter();
}

int ElementList::shown() const {
  int count = 0;
  for (int i = 0; i < list_->count(); ++i) {
    if (!list_->item(i)->isHidden()) ++count;
  }
  return count;
}

void ElementList::Choose(model::RoleChoice role, model::PadsChoice pads,
                         model::DomainChoice domain) {
  role_->setCurrentIndex(static_cast<int>(role));
  pads_->setCurrentIndex(static_cast<int>(pads));
  domain_->setCurrentIndex(static_cast<int>(domain));
}

model::FactoryFilter ElementList::Chosen() const {
  model::FactoryFilter f;
  f.text = search_->text().trimmed().toStdString();
  f.role = model::RoleChoices()[role_->currentIndex()].value;
  f.pads = model::PadsChoices()[pads_->currentIndex()].value;
  f.domain = model::DomainChoices()[domain_->currentIndex()].value;
  return f;
}

void ElementList::Filter() {
  const model::FactoryFilter chosen = Chosen();
  model::FactoryFilter text_only;
  text_only.text = chosen.text;
  const bool choices = chosen.role != model::RoleChoice::kAny ||
                       chosen.pads != model::PadsChoice::kAny ||
                       chosen.domain != model::DomainChoice::kAny;
  for (int i = 0; i < list_->count(); ++i) {
    QListWidgetItem* item = list_->item(i);
    if (item->data(kTemplateRole).toBool()) {
      // A template has no role or pads of its own: only the text finds it.
      model::FactoryEntry as_entry;
      as_entry.factory = item->data(kNameRole).toString().toStdString();
      item->setHidden(choices || !model::Matches(text_only, as_entry));
      continue;
    }
    const auto at = static_cast<std::size_t>(item->data(kIndexRole).toInt());
    item->setHidden(!model::Matches(chosen, factories_[at]));
  }
  const int narrowing = (chosen.role != model::RoleChoice::kAny ? 1 : 0) +
                        (chosen.pads != model::PadsChoice::kAny ? 1 : 0) +
                        (chosen.domain != model::DomainChoice::kAny ? 1 : 0);
  filters_->setText(narrowing ? QString("Filter · %1").arg(narrowing)
                              : "Filter");
  filters_->setProperty("active", narrowing > 0);
  filters_->style()->unpolish(filters_);
  filters_->style()->polish(filters_);
  count_->setVisible(chosen.Any());
  count_->setText(QString("%1 of %2 shown").arg(shown()).arg(list_->count()));
}

void ElementList::Add(QListWidgetItem* item) {
  const std::string name = item->data(kNameRole).toString().toStdString();
  if (item->data(kTemplateRole).toBool()) {
    emit TemplateAdded(name);
  } else {
    emit FactoryAdded(name);
  }
}

}  // namespace gps::ui
