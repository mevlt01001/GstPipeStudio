// searchfield.h – a line to search in, with room for a button at its end.
// Secret: how it looks and is cleared (its ×, or Esc).
// SPDX-License-Identifier: MIT
#ifndef GPS_QTUI_SEARCHFIELD_H_
#define GPS_QTUI_SEARCHFIELD_H_

#include <QFrame>
#include <QObject>
#include <QString>

class QEvent;
class QHBoxLayout;
class QLineEdit;
class QPaintEvent;
class QToolButton;
class QWidget;

namespace gps::qtui {

class SearchField : public QFrame {
 public:
  explicit SearchField(const QString& placeholder, QWidget* parent = nullptr);

  QLineEdit& Line() const { return *line_; }
  void AddAtEnd(QWidget* button);

 protected:
  void paintEvent(QPaintEvent* event) override;
  bool eventFilter(QObject* watched, QEvent* event) override;

 private:
  QHBoxLayout* layout_;
  QLineEdit* line_;
  QToolButton* clear_;
};

}  // namespace gps::qtui

#endif  // GPS_QTUI_SEARCHFIELD_H_
