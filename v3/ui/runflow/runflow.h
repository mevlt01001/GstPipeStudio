// runflow.h – the document validated and run, off the GUI thread, and shown.
// Secret (C37, the run flow): that an edit validates after
// doc.validationschedule's pause and cancels the validation that runs; how a
// validation and a run go off the GUI thread and their answers come back; where
// they are shown (the validation pane, the log, the metrics, the canvas's
// notes). The window says when; this carries it out.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_RUNFLOW_RUNFLOW_H_
#define GPS_V3_UI_RUNFLOW_RUNFLOW_H_

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>

#include <QObject>
#include <QTimer>

#include "doc/session/session.h"
#include "doc/trend/trend.h"
#include "doc/validationschedule/validationschedule.h"
#include "engine/api/api.h"
#include "qtui/background.h"

class QTabWidget;

namespace gps::ui {

class CanvasView;
class LogPane;
class MetricsPane;
class ValidationPane;

class RunFlow : public QObject {
  Q_OBJECT

 public:
  struct Views {
    QTabWidget& panes;  // the one shown is changed to the answer's
    ValidationPane& validation;
    LogPane& log;
    MetricsPane& metrics;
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

  void Edited();       // validated after the pause
  void ValidateNow();  // a document is opened, or Validate is asked
  void Cancel();       // the validation that runs
  // The document's numbers go: it is not the one that ran.
  void Forget();
  std::optional<std::string> Run();  // why not
  void Stop();                       // its end comes as usual
  void EndNow();                     // stopped and waited for: closing

  bool validating() const { return schedule_.running(); }
  // It takes long: an element is still starting, as one that loads a model.
  bool ValidatingLong() const { return validating() && long_; }
  bool running() const { return run_.has_value(); }
  bool idle() const;  // nothing runs and no validation is due

 signals:
  void Changed();    // validating or running is not what it was
  void Validated();  // the document has a new answer
  void RunEnded();

 private:
  class Observer;

  void Schedule();
  void Validate();
  void Sampled(const engine::MetricsSample& sample);
  void Finished(const engine::RunResult& result);

  doc::Session& session_;
  engine::Engine& engine_;
  qtui::Background& background_;
  Views views_;
  std::function<bool()> engine_ready_;
  std::function<bool()> busy_;
  doc::ValidationSchedule schedule_;
  QTimer timer_;
  QTimer long_timer_;
  bool long_ = false;  // the validation that runs has taken kLongMs
  std::shared_ptr<engine::CancelToken> token_;  // of the validation that runs
  std::optional<engine::RunHandle> run_;
  doc::Trend trend_;  // of the last run, shown until the document changes
  std::map<std::string, std::string> owners_;  // its elements' boxes
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_RUNFLOW_RUNFLOW_H_
