// definitionform.h – a custom element's definition, filled in by hand.
// Secret (C37, the definition's form): which of a definition's fields a
// person fills in, in which words. What is right, the workshop says.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_DEFINITIONFORM_DEFINITIONFORM_H_
#define GPS_V3_UI_DEFINITIONFORM_DEFINITIONFORM_H_

#include <string>
#include <vector>

#include <QWidget>

#include "forge/spec/spec.h"

class QComboBox;
class QFrame;
class QLabel;
class QLineEdit;
class QVBoxLayout;

namespace gps::ui {

class DefinitionForm : public QWidget {
  Q_OBJECT

 public:
  explicit DefinitionForm(QWidget* parent = nullptr);
  DefinitionForm(const DefinitionForm&) = delete;
  DefinitionForm& operator=(const DefinitionForm&) = delete;
  ~DefinitionForm() override;

  void Show(const forge::Spec& spec);
  void ShowError(const std::string& why);  // why it was not taken; "": none
  forge::Spec Filled() const;              // the definition as it is filled in

 signals:
  void Applied();
  void Left();  // without

 private:
  struct PropertyRow {
    QFrame* card;
    QLineEdit *name, *blurb, *initial, *min, *max;
    QComboBox* type;
    forge::Property was;  // what the form does not show stays
  };
  struct PortRow {
    QComboBox* caps;
    QLineEdit* detail;
  };
  void AddProperty(const forge::Property& property);
  void Limits(const PropertyRow& row);  // only a number has them

  forge::Spec spec_;
  QLineEdit *name_, *description_, *author_, *klass_;
  QVBoxLayout *ports_box_, *properties_box_;
  std::vector<PortRow> ports_;
  std::vector<PropertyRow> properties_;
  QLabel* error_;
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_DEFINITIONFORM_DEFINITIONFORM_H_
