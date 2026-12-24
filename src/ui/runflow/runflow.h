// runflow.h – the document checked and run, off the GUI thread, and shown.
// Secret: that an edit is checked after doc.validationschedule's pause and ends
// the check that runs; how a check and a run go off the GUI thread and their
// answers come back; where they are shown (the problems, the log, the numbers,
// the canvas). The window says when; this carries it out.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_RUNFLOW_RUNFLOW_H_
#define GPS_UI_RUNFLOW_RUNFLOW_H_

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

#include "doc/pace/pace.h"
#include "doc/problems/problems.h"
#include "doc/remedy/remedy.h"
#include "doc/session/session.h"
#include "doc/standing/standing.h"
#include "doc/trend/trend.h"
#include "doc/validationschedule/validationschedule.h"
#include "engine/api/api.h"
#include "engine/explain/explain.h"
#include "qtui/background.h"

namespace gps::ui {

class CanvasView;
class LivePane;
class LogPane;
class ProblemsPane;

class RunFlow : public QObject {
  Q_OBJECT

 public:
  struct Views {
    ProblemsPane& problems;
    LogPane& log;
    LivePane& live;
    CanvasView& canvas;
  };
  // engine_ready: a validation needs it. busy: other work runs off the GUI
  // thread; a validation that is due waits for it.
  RunFlow(doc::Session& session, engine::Engine& engine,
          qtui::Background& background, Views views,
          std::function<bool()> engine_ready, std::function<bool()> busy);
  RunFlow(const RunFlow&) = delete;
  RunFlow& operator=(const RunFlow&) = delete;
  ~RunFlow() override;  // a run is stopped and waited for

  void Edited();  // checked after the pause
  // Another document is here. held: it is not checked, however it is changed,
  // before the user asks.
  void Hold(bool held);
  bool held() const { return schedule_.held(); }
  // look: the user waits for the answer (an import), and is shown it.
  void CheckNow(bool look);
  void Ask();     // the user's own: also of one that is held
  void Cancel();  // the check that runs
  // The document's numbers go: it is not the one that ran.
  void Forget();
  std::optional<std::string> Run();  // why not
  void Stop();                       // its end comes as usual; again: at once
  void EndNow();                     // stopped and waited for: closing

  // What would help the run along, of this document's own elements.
  std::optional<doc::Remedy> Help() const;

  bool validating() const { return schedule_.running(); }
  bool running() const { return run_.has_value(); }
  bool idle() const;                   // nothing runs and no check is due
  void Fill(doc::Facts& facts) const;  // all it knows: not the state

 signals:
  void Changed();  // checking or running is not what it was
  void Ticked();   // another second of the run has gone
  void Checked(bool asked, bool problems);  // the document has a new answer
  void RunBegan();
  void RunEnded();

 private:
  class Observer;

  void Begin(bool look);  // a check, of all of it
  void Schedule();
  void Check();
  void ShowProblems(std::vector<doc::Problem> problems,
                    const std::string& otherwise);
  void Sampled(const engine::MetricsSample& sample);
  void Tell(const std::optional<engine::Explanation>& explanation);
  void ShowNumbers();
  void Finished(const engine::RunResult& result);
  void MarkBoxes();  // the slowest, those with a problem

  doc::Session& session_;
  engine::Engine& engine_;
  qtui::Background& background_;
  Views views_;
  std::function<bool()> engine_ready_;
  std::function<bool()> busy_;
  doc::ValidationSchedule schedule_;
  QTimer timer_;
  QTimer slow_timer_;
  bool slow_ = false;   // the check that runs has taken kSlowMs
  bool asked_ = false;  // for the check that is due or runs
  bool fresh_ = false;  // that check plays even what was played before
  std::vector<doc::Problem> problems_;
  std::optional<engine::Explainer> explainer_;  // of the last run
  std::optional<engine::Explanation> explanation_;
  std::optional<engine::RunResult> ended_;      // the last run, if it is this
                                                // document's as it is now
  std::shared_ptr<engine::CancelToken> token_;  // of the check that runs
  std::optional<engine::RunHandle> run_;
  bool stopping_ = false;  // it was asked to
  QElapsedTimer playing_;  // since the run began
  QTimer tick_;
  std::optional<double> shown_ms_;  // the last sample whose numbers are shown
  doc::Trend trend_;  // of the last run, shown until the document changes
  std::map<std::string, std::string> owners_;  // its elements' boxes
};

}  // namespace gps::ui

#endif  // GPS_UI_RUNFLOW_RUNFLOW_H_
