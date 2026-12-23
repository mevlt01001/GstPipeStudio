// logpane.h – what a run says, line by line, and how it ended.
// Secret (C37, the panels): how a run's end is worded.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_PANES_LOGPANE_H_
#define GPS_V3_UI_PANES_LOGPANE_H_

#include <string>

#include <QObject>
#include <QWidget>

#include "engine/api/api.h"

class QPlainTextEdit;

namespace gps::ui {

class LogPane : public QWidget {
  Q_OBJECT

 public:
  explicit LogPane(QWidget* parent = nullptr);
  LogPane(const LogPane&) = delete;
  LogPane& operator=(const LogPane&) = delete;
  ~LogPane() override;

  void Clear();  // a run starts
  void Append(const std::string& line);
  void Finished(const engine::RunResult& result);
  std::string text() const;

 private:
  QPlainTextEdit* text_;
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_PANES_LOGPANE_H_
