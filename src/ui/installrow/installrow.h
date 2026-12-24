// installrow.h – the command that brings what is missing, and a button that
// copies it.
// Secret: how it is shown and that it only copies: the studio installs nothing.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_INSTALLROW_INSTALLROW_H_
#define GPS_UI_INSTALLROW_INSTALLROW_H_

#include <string>

#include <QWidget>

class QLineEdit;
class QPushButton;

namespace gps::ui {

class InstallRow : public QWidget {
 public:
  explicit InstallRow(QWidget* parent = nullptr);  // hidden: it has none

  void Show(const std::string& command);  // "": hidden
  std::string Command() const;
  QPushButton* Button() const { return copy_; }

 private:
  QLineEdit* command_;
  QPushButton* copy_;
};

}  // namespace gps::ui

#endif  // GPS_UI_INSTALLROW_INSTALLROW_H_
