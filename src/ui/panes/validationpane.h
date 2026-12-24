// validationpane.h – what the last validation said, a row per problem.
// Secret: how a report is worded and listed.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_PANES_VALIDATIONPANE_H_
#define GPS_UI_PANES_VALIDATIONPANE_H_

#include <string>

#include <QObject>
#include <QWidget>

#include "doc/session/session.h"

class QEvent;
class QLabel;
class QTreeWidget;

namespace gps::ui {

class InstallRow;

class ValidationPane : public QWidget {
  Q_OBJECT

 public:
  explicit ValidationPane(QWidget* parent = nullptr);
  ValidationPane(const ValidationPane&) = delete;
  ValidationPane& operator=(const ValidationPane&) = delete;
  ~ValidationPane() override;

  // Its status and message on top; diagnostics, refused links, pads that
  // never came, free pads and the elements no source leads to below.
  void Show(const doc::Validation& validation);
  void ShowText(const std::string& text);  // "Not validated yet", no rows
  int rows() const;
  // The command that brings the elements that are not installed.
  const InstallRow& Install() const { return *install_; }

 protected:
  void changeEvent(QEvent* event) override;  // the colours: again

 signals:
  void ElementClicked(const std::string& element);  // a row of one

 private:
  void Row(const std::string& element, const std::string& pad,
           const std::string& message, bool error);

  enum class Tone { kMuted, kError, kGood, kWarning };
  void Color();  // the status and the rows, in the scheme's colours

  QLabel* status_;
  QTreeWidget* rows_;
  InstallRow* install_;
  Tone tone_ = Tone::kMuted;
};

}  // namespace gps::ui

#endif  // GPS_UI_PANES_VALIDATIONPANE_H_
