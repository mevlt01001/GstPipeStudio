// trialview.h – the picture before and after a custom element, moving.
// Secret (C37, the trial): how the two are shown side by side in step, and
// what is said beside them. The pictures and the words are forge.trial's.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_TRIALVIEW_TRIALVIEW_H_
#define GPS_V3_UI_TRIALVIEW_TRIALVIEW_H_

#include <cstddef>
#include <string>

#include <QObject>
#include <QTimer>
#include <QWidget>

#include "forge/trial/trial.h"

class QLabel;
class QToolButton;

namespace gps::ui {

class MovingPicture;

class TrialView : public QWidget {
  Q_OBJECT

 public:
  explicit TrialView(QWidget* parent = nullptr);
  TrialView(const TrialView&) = delete;
  TrialView& operator=(const TrialView&) = delete;
  ~TrialView() override;

  void Show(const forge::Trial& trial);
  void ShowText(const std::string& text);  // no pictures: why not, or not yet
  bool Moving() const { return step_.isActive(); }
  std::string text() const;

 signals:
  void UseWanted();  // the element, in a pipeline of its own

 private:
  MovingPicture* before_;
  MovingPicture* after_;
  QLabel* arrow_;
  QLabel* words_;
  QToolButton* use_;
  QTimer step_;
  std::size_t at_ = 0;
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_TRIALVIEW_TRIALVIEW_H_
