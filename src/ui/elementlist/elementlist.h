// elementlist.h – what there is to add to a pipeline, to choose from.
// Secret: how it is listed (groups that open and close, a row each), and how
// the search and the role, pads and domain choices are shown. Which groups
// there are and what a search finds are model.stock's.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_ELEMENTLIST_ELEMENTLIST_H_
#define GPS_UI_ELEMENTLIST_ELEMENTLIST_H_

#include <set>
#include <string>

#include <QObject>
#include <QPoint>
#include <QWidget>

#include "model/factoryfilter/factoryfilter.h"
#include "model/stock/stock.h"

class QComboBox;
class QEvent;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QToolButton;

namespace gps::qtui {
class SearchField;
}  // namespace gps::qtui

namespace gps::ui {

class ElementList : public QWidget {
  Q_OBJECT

 public:
  explicit ElementList(QWidget* parent = nullptr);
  ElementList(const ElementList&) = delete;
  ElementList& operator=(const ElementList&) = delete;
  ~ElementList() override;

  void Show(const model::Stock& stock);  // the search and the choices stay
  int shown() const;  // how many elements and templates are listed now
  // The choices, as the filter panel shows them; the typed text stays.
  void Choose(model::RoleChoice role, model::PadsChoice pads,
              model::DomainChoice domain);

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override;

 signals:
  // A double click, or Enter on the chosen one. A row dragged out is a
  // qtui::Dragged; who takes it adds it.
  void FactoryAdded(const std::string& factory);
  void TemplateAdded(const std::string& name);
  // A right click on one; at: a place of the screen.
  void TemplateMenuWanted(const std::string& name, const QPoint& at);

 private:
  void Fill();
  void Add(const model::StockItem& item);  // a row
  void Press(QListWidgetItem* item);       // a head: it opens or closes
  void Take(const QListWidgetItem* item);
  model::FactoryFilter Chosen() const;

  model::Stock stock_;
  std::set<std::string> turned_;  // groups that are not as they are at first
  qtui::SearchField* search_;
  QToolButton* choices_;  // shows and hides the panel
  QWidget* panel_;
  QComboBox* role_;
  QComboBox* pads_;
  QComboBox* domain_;
  QLabel* found_;
  QListWidget* list_;
};

}  // namespace gps::ui

#endif  // GPS_UI_ELEMENTLIST_ELEMENTLIST_H_
