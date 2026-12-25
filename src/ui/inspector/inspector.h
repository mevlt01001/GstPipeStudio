// inspector.h – what is selected, with its properties to look at and change.
// Secret: how it is headed, searched and listed, and that a row that is being
// worked on stays where it is while the document answers. What a selection
// has to show is doc.view's.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_INSPECTOR_INSPECTOR_H_
#define GPS_UI_INSPECTOR_INSPECTOR_H_

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <QFrame>
#include <QObject>
#include <QString>

#include "doc/view/view.h"
#include "model/catalog/catalog.h"
#include "ui/look/look.h"

class QKeyEvent;
class QLabel;
class QPaintEvent;
class QScrollArea;
class QShowEvent;
class QToolButton;
class QVBoxLayout;
class QWidget;

namespace gps::qtui {
class SearchField;
}  // namespace gps::qtui

namespace gps::ui {

class Field;

class Inspector : public QFrame {
  Q_OBJECT

 public:
  explicit Inspector(QWidget* parent = nullptr);
  Inspector(const Inspector&) = delete;
  Inspector& operator=(const Inspector&) = delete;
  ~Inspector() override;

  // false: there is nothing to show, and nothing is shown.
  bool Show(const doc::Shown& shown);
  // The document's parameters: what can be set from outside, name -> what each
  // sets.
  void ShowOutside(const doc::Values& parameters);
  void SetCanEdit(bool can);  // off: only looked at

 signals:
  // nullopt: back to the default.
  void Changed(const std::string& property,
               const std::optional<std::string>& value);
  void ParameterWanted(const std::string& property);  // set it from outside
  void ParameterUnwanted(const std::string& name);    // no longer
  void CapsChanged(const std::string& caps);
  void SinkPadChanged(const std::string& property,
                      const std::optional<std::string>& value);
  void OpenWanted();   // the template shown, in a tab
  void CloseWanted();  // its ×, or Esc

 protected:
  void paintEvent(QPaintEvent* event) override;  // the badge
  void showEvent(QShowEvent* event) override;
  void keyPressEvent(QKeyEvent* event) override;

 private:
  using Tell = std::function<void(const std::string&,
                                  const std::optional<std::string>&)>;
  // Another one is shown: whose, and what it is. false: it is there already,
  // with these properties, and only its values are to be shown.
  bool Begin(const std::string& title, const std::string& what, Look look,
             const std::vector<std::string>& names);
  void Add(const model::PropertyInfo& property, const Tell& tell, bool outside);
  void ShowValues(const doc::Values& values, const doc::Values& outside);
  void AddWords(const std::string& text);  // over what follows
  void AddTold(const std::string& name, const std::string& value);
  void Sift();  // the rows the search lets through
  // The rows are laid out now, not with the next events: until then they stand
  // squeezed into the height of the view, and could be seen so.
  void GiveRoom();

  Look look_;
  std::vector<std::string> names_;
  std::vector<Field*> fields_;
  bool can_edit_ = true;
  QLabel* title_;
  QLabel* what_;
  QToolButton* open_;
  QLabel* running_;  // why nothing can be changed
  qtui::SearchField* search_;
  QToolButton* changed_;  // how many are; pressed: only those
  QLabel* none_;
  QScrollArea* scroll_;
  QWidget* rows_ = nullptr;
  QVBoxLayout* list_ = nullptr;
};

}  // namespace gps::ui

#endif  // GPS_UI_INSPECTOR_INSPECTOR_H_
