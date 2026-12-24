// field.h – one property to change: its name, its value, what it does.
// Secret: which editor a kind of value gets, how a value that is not the
// default looks and goes back to it, and where it is let be set from outside.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_INSPECTOR_FIELD_H_
#define GPS_UI_INSPECTOR_FIELD_H_

#include <functional>
#include <optional>
#include <string>

#include <QObject>
#include <QString>
#include <QStringList>
#include <QWidget>

#include "model/catalog/catalog.h"

class QEnterEvent;
class QEvent;
class QLabel;
class QToolButton;

namespace gps::ui {

class Field : public QWidget {
  Q_OBJECT

 public:
  // outside: it can be set from outside.
  Field(const model::PropertyInfo& property, bool outside);

  const std::string& name() const { return name_; }
  // nullopt: it has its default. parameter: what sets it from outside, or "".
  void Show(const std::optional<std::string>& value,
            const std::string& parameter);
  bool Changed() const { return changed_; }   // set here, or from outside
  bool Fits(const QStringList& words) const;  // its name, what it does
  void SetCanEdit(bool can);

 signals:
  void Told(const std::optional<std::string>& value);  // nullopt: the default
  void OutsideWanted();
  void OutsideUnwanted(const std::string& parameter);

 protected:
  void enterEvent(QEnterEvent* event) override;
  void leaveEvent(QEvent* event) override;

 private:
  QWidget* Editor(const model::PropertyInfo& property);  // sets put_
  void ShowSigns();

  std::string name_;
  QString text_;  // what a search looks through
  std::string default_;
  bool changed_ = false;
  bool can_edit_ = true;
  std::string parameter_;
  std::function<void(const std::string&, bool set)> put_;  // into the editor
  QWidget* editor_;
  QLabel* is_changed_;
  QToolButton* reset_;
  QToolButton* outside_ = nullptr;
  QLabel* set_as_ = nullptr;
};

}  // namespace gps::ui

#endif  // GPS_UI_INSPECTOR_FIELD_H_
