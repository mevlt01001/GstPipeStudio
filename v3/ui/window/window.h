// window.h – the main window: menus, panels, one document at work.
// Secret (C37, the window, and its flow): edit → validate after a pause, run,
// and the questions before a document is left. Every engine call that waits
// goes through qtui::Background: the window never waits.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_WINDOW_WINDOW_H_
#define GPS_V3_UI_WINDOW_WINDOW_H_

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <QMainWindow>
#include <QObject>
#include <QTimer>

#include "commands/commands.h"
#include "doc/editrules/editrules.h"
#include "doc/environment/environment.h"
#include "doc/library/library.h"
#include "doc/session/session.h"
#include "doc/trend/trend.h"
#include "doc/validationschedule/validationschedule.h"
#include "engine/api/api.h"
#include "model/graph/graph.h"
#include "qtui/background.h"
#include "qtui/prompt.h"
#include "ui/canvas/canvas.h"

class QAction;
class QCloseEvent;
class QLabel;
class QPushButton;
class QStackedWidget;
class QTabWidget;
class QWidget;

namespace gps::ui {

class ElementList;
class LogPane;
class MetricsPane;
class PropertyForm;
class ValidationPane;

class Window : public QMainWindow {
  Q_OBJECT

 public:
  // engine: the studio's; its catalog is kept here (doc::Library). check:
  // whether it can be used, asked off the GUI thread at Start and on Retry.
  // prompt: nullptr asks with Qt's dialogs.
  Window(engine::Engine& engine, std::vector<std::string> template_libraries,
         std::function<doc::Readiness()> check, qtui::Prompt* prompt = nullptr);
  Window(const Window&) = delete;
  Window& operator=(const Window&) = delete;
  ~Window() override;  // a run is stopped and waited for

  void Start();
  void Open(const std::string& path);  // its changes asked about first

  // What tests and the gate look at.
  bool idle() const;  // nothing runs in the background, no validation is due
  const doc::Session& session() const { return session_; }
  QAction* action(commands::Command command) const;
  CanvasView& canvas() const { return *canvas_; }
  ElementList& elements() const { return *elements_; }
  PropertyForm& properties() const { return *properties_; }
  ValidationPane& validation() const { return *validation_; }
  LogPane& log() const { return *log_; }
  MetricsPane& metrics() const { return *metrics_; }

 protected:
  void closeEvent(QCloseEvent* event) override;

 private:
  class Observer;
  using Change = std::function<doc::Why(doc::Editor&)>;

  void BuildMenus();
  void Do(commands::Command command);
  void Refresh();  // menus, title, status: soon, once
  void RefreshNow();

  void Edit(const Change& change);
  void Changed();  // after an edit, an undo or a redo
  void ShowDocument();
  void ShowProperties(const Selection& selection);
  // Asks the catalog off the GUI thread for what is not kept yet, then then().
  void WithFactories(const std::vector<std::string>& factories,
                     const std::function<void()>& then);
  std::vector<std::string> FactoriesOf(const model::Graph& graph) const;
  void ListElements();
  void Opened();  // a new document is here: show it, validate at once

  void Schedule();
  void Validate();
  void Run();
  void Sampled(const engine::MetricsSample& sample);
  void RunFinished(const engine::RunResult& result);

  bool AskDiscard();  // true: go on
  void New();
  void OpenAsked();
  void Import();
  bool Save();
  bool SaveAs();
  void SaveTemplate();
  void Busy(int change);
  void Say(const std::string& text);  // the status bar, for a while

  doc::Library library_;
  doc::Session session_;
  std::function<doc::Readiness()> check_;
  std::unique_ptr<qtui::Prompt> own_prompt_;
  qtui::Prompt* prompt_;
  doc::Readiness ready_;
  doc::ValidationSchedule schedule_;
  std::shared_ptr<engine::CancelToken> token_;  // of the validation that runs
  std::optional<engine::RunHandle> run_;
  doc::Trend trend_;  // of the last run, shown until the document changes
  std::map<std::string, std::string> owners_;  // its elements' boxes
  int busy_ = 0;
  bool started_ = false;  // the first check has answered

  CanvasView* canvas_;
  ElementList* elements_;
  PropertyForm* properties_;
  ValidationPane* validation_;
  LogPane* log_;
  MetricsPane* metrics_;
  QTabWidget* panes_;
  QStackedWidget* center_;
  QLabel* not_ready_;
  QLabel* status_;
  QPushButton* cancel_;
  std::map<commands::Command, QAction*> actions_;
  QTimer validation_timer_;
  QTimer refresh_timer_;
  qtui::Background background_;  // last: gone first, its work waited for
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_WINDOW_WINDOW_H_
