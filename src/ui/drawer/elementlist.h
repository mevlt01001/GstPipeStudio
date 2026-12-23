// elementlist.h – the installed elements and the library's templates, to add.
// Secret (C37, the drawer): how they are listed (a row: the name, its long
// name, NVIDIA's mark), and how the search and the role, pads and domain
// choices are shown. What a search and the choices leave is
// model.factoryfilter's.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_DRAWER_ELEMENTLIST_H_
#define GPS_V3_UI_DRAWER_ELEMENTLIST_H_

#include <string>
#include <vector>

#include <QObject>
#include <QWidget>

#include "model/catalog/catalog.h"
#include "model/factoryfilter/factoryfilter.h"

class QComboBox;
class QEvent;
class QLabel;
class QLineEdit;
class QToolButton;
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
  int shown() const;  // how many the search and the choices leave
  // The choices, as the filter panel shows them; the typed text stays.
  void Choose(model::RoleChoice role, model::PadsChoice pads,
              model::DomainChoice domain);

 protected:
  void changeEvent(QEvent* event) override;  // the colours: again

 signals:
  // A double click, or Enter on the chosen one. A row dragged out is a
  // qtui::Dragged; who takes it adds it.
  void FactoryAdded(const std::string& factory);
  void TemplateAdded(const std::string& name);

 private:
  void Filter();
  void Add(QListWidgetItem* item);
  model::FactoryFilter Chosen() const;

  std::vector<model::FactoryEntry> factories_;
  QLineEdit* search_;
  QToolButton* filters_;  // shows and hides the panel; says how many
  QWidget* panel_;
  QComboBox* role_;
  QComboBox* pads_;
  QComboBox* domain_;
  QLabel* count_;
  QListWidget* list_;
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_DRAWER_ELEMENTLIST_H_
