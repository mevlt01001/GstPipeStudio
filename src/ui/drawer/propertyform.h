// propertyform.h – the properties of what is selected, to change.
// Secret (C37, the drawer): which editor a property kind gets (a check box, a
// list, a line), and that every row can go back to its default.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_DRAWER_PROPERTYFORM_H_
#define GPS_V3_UI_DRAWER_PROPERTYFORM_H_

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <QObject>
#include <QString>
#include <QWidget>

#include "model/catalog/catalog.h"

class QFormLayout;
class QLabel;
class QLineEdit;
class QToolButton;

namespace gps::ui {

// Set values by name; one that is not here has its default.
using Values = std::map<std::string, std::string>;

class PropertyForm : public QWidget {
  Q_OBJECT

 public:
  explicit PropertyForm(QWidget* parent = nullptr);
  PropertyForm(const PropertyForm&) = delete;
  PropertyForm& operator=(const PropertyForm&) = delete;
  ~PropertyForm() override;

  // Nothing selected: the document's parameters, name -> what each sets.
  void ShowNothing(const Values& parameters = {});
  void ShowSeveral(int boxes);  // selected at once: nothing to set
  // Its writable properties; an object, boxed or pointer one is not text.
  // outside: property -> the parameter that sets it when the pipeline is used.
  void ShowElement(const std::string& name, const model::FactoryInfo& info,
                   const Values& values, const Values& outside = {});
  // A reference: its template's parameters.
  void ShowTemplate(const std::string& name, const std::string& template_name,
                    const std::vector<std::string>& parameters,
                    const Values& values, const Values& outside = {});
  // A link: its caps, its sink pad's properties (compositor's xpos), and what
  // flowed in it, said by name.
  void ShowLink(
      const std::string& title, const std::string& caps,
      const std::vector<model::PropertyInfo>& sink_pad, const Values& values,
      const std::vector<std::pair<std::string, std::string>>& flowed = {});

 signals:
  // nullopt: back to the default.
  void Changed(const std::string& property,
               const std::optional<std::string>& value);
  void ParameterWanted(const std::string& property);  // set it from outside
  void ParameterUnwanted(const std::string& name);    // no longer
  void CapsChanged(const std::string& caps);
  void SinkPadChanged(const std::string& property,
                      const std::optional<std::string>& value);

 private:
  using Tell = std::function<void(const std::string&,
                                  const std::optional<std::string>&)>;
  void Start(const std::string& title, const std::string& subtitle);
  void AddRow(const model::PropertyInfo& property, const Values& values,
              const Tell& tell, const Values* outside = nullptr);
  void Sift();  // the rows the filter lets through

  QLabel* title_;
  QLabel* subtitle_;
  QWidget* rows_;
  QFormLayout* form_;
  QWidget* filter_;  // both below
  QLineEdit* search_;
  QToolButton* changed_;
  QLabel* none_;
  struct Row {
    QWidget* field;
    QString text;  // its name and what it does
    bool set;      // not the default
  };
  std::vector<Row> found_;
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_DRAWER_PROPERTYFORM_H_
