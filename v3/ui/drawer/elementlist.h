// elementlist.h – the installed elements and the library's templates, to add.
// Secret (C37, the drawer): how they are listed and searched.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_DRAWER_ELEMENTLIST_H_
#define GPS_V3_UI_DRAWER_ELEMENTLIST_H_

#include <string>
#include <vector>

#include <QObject>
#include <QWidget>

#include "model/catalog/catalog.h"

class QEvent;
class QLineEdit;
class QListWidget;
class QListWidgetItem;

namespace gps::ui {

class ElementList : public QWidget {
  Q_OBJECT

 public:
  explicit ElementList(QWidget* parent = nullptr);
  ElementList(const ElementList&) = delete;
  ElementList& operator=(const ElementList&) = delete;
  ~ElementList() override;

  // Templates first, then the factories; the search stays.
  void Show(const std::vector<model::FactoryEntry>& factories,
            const std::vector<std::string>& templates);
  int shown() const;  // how many the search leaves

 protected:
  void changeEvent(QEvent* event) override;  // the colours: again

 signals:
  // A double click, or Enter on the chosen one.
  void FactoryAdded(const std::string& factory);
  void TemplateAdded(const std::string& name);

 private:
  void Filter();
  void Add(QListWidgetItem* item);

  QLineEdit* search_;
  QListWidget* list_;
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_DRAWER_ELEMENTLIST_H_
