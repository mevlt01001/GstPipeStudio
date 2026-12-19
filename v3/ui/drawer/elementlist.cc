// elementlist.cc – see elementlist.h.
// SPDX-License-Identifier: MIT
#include "ui/drawer/elementlist.h"

#include <string>
#include <vector>

#include <QEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QString>
#include <QVBoxLayout>
#include <QVariant>
#include <QWidget>
#include <Qt>

#include "model/catalog/catalog.h"
#include "qtui/theme.h"

namespace gps::ui {
namespace {

constexpr int kNameRole = Qt::UserRole;          // the factory or template
constexpr int kTemplateRole = Qt::UserRole + 1;  // true: a template
constexpr int kSearchRole = Qt::UserRole + 2;    // what the search reads

}  // namespace

ElementList::ElementList(QWidget* parent)
    : QWidget(parent), search_(new QLineEdit), list_(new QListWidget) {
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  search_->setPlaceholderText("Search elements");
  search_->setClearButtonEnabled(true);
  layout->addWidget(search_);
  layout->addWidget(list_);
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
  if (!qtui::IsSchemeChange(*event)) return;
  for (int i = 0; i < list_->count(); ++i) {
    QListWidgetItem* item = list_->item(i);
    if (item->data(kTemplateRole).toBool()) {
      item->setForeground(qtui::Current().accent);
    }
  }
}

void ElementList::Show(const std::vector<model::FactoryEntry>& factories,
                       const std::vector<std::string>& templates) {
  list_->clear();
  for (const std::string& name : templates) {
    auto* item =
        new QListWidgetItem("template " + QString::fromStdString(name));
    item->setData(kNameRole, QString::fromStdString(name));
    item->setData(kTemplateRole, true);
    item->setData(kSearchRole, QString::fromStdString(name));
    item->setForeground(qtui::Current().accent);
    list_->addItem(item);  // the list owns it
  }
  for (const model::FactoryEntry& f : factories) {
    auto* item = new QListWidgetItem(QString::fromStdString(f.factory));
    item->setData(kNameRole, QString::fromStdString(f.factory));
    item->setData(kTemplateRole, false);
    item->setData(
        kSearchRole,
        QString::fromStdString(f.factory + " " + f.long_name + " " + f.klass));
    item->setToolTip(QString::fromStdString(f.long_name + "\n" + f.klass));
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

void ElementList::Filter() {
  const QString text = search_->text().trimmed();
  for (int i = 0; i < list_->count(); ++i) {
    QListWidgetItem* item = list_->item(i);
    item->setHidden(!text.isEmpty() &&
                    !item->data(kSearchRole)
                         .toString()
                         .contains(text, Qt::CaseInsensitive));
  }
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
