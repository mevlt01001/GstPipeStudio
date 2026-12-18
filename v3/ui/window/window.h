// window.h – the main window: menus, panels, one document at work.
// Secret (C37, the window): how the panels are laid out, which command is on
// (commands' rules from the window's state), and what an edit, a selection or
// a click becomes. Its flows are its parts: ui.fileflow asks and writes files,
// ui.runflow validates and runs, ui.exportflow packages, ui.docview says what
// is shown. Every engine
// call that waits goes through qtui::Background: the window never waits.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_WINDOW_WINDOW_H_
#define GPS_V3_UI_WINDOW_WINDOW_H_

#include <functional>
#include <map>
#include <memory>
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
#include "qtui/background.h"
#include "qtui/prompt.h"
#include "ui/canvas/canvas.h"
#include "ui/exportflow/exportflow.h"
#include "ui/fileflow/fileflow.h"
#include "ui/runflow/runflow.h"

class QAction;
class QCloseEvent;
class QLabel;
class QPushButton;
class QStackedWidget;
class QTabWidget;

namespace gps::ui {

class ElementList;
class LogPane;
class MetricsPane;
class PropertyForm;
class ValidationPane;

class Window : public QMainWindow {
  Q_OBJECT

 public:
  struct Folders {                                // absolute
    std::vector<std::string> template_libraries;  // doc::Session's
    ExportFlow::Folders packaging;                // the kit, the plugins
  };
  // engine: the studio's; its catalog is kept here (doc::Library). check:
  // whether it can be used, asked off the GUI thread at Start and on Retry.
  // prompt: nullptr asks with Qt's dialogs.
  Window(engine::Engine& engine, Folders folders,
         std::function<doc::Readiness()> check, qtui::Prompt* prompt = nullptr);
  Window(const Window&) = delete;
  Window& operator=(const Window&) = delete;
  ~Window() override;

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
  using Change = std::function<doc::Why(doc::Editor&)>;

  void Lay();  // the panels
  void BuildMenus();
  void Connect();  // what the panels say
  void Do(commands::Command command);
  void Refresh();  // menus, title, status: soon, once
  void RefreshNow();

  void Edit(const Change& change);
  void Changed();  // after an edit, an undo or a redo
  void ShowDocument();
  // Asks the catalog off the GUI thread for what is not kept yet, then then().
  void WithFactories(const std::vector<std::string>& factories,
                     const std::function<void()>& then);
  void ListElements();
  void Opened();  // a new document is here: show it, validate at once
  void Busy(int change);
  void Say(const std::string& text);  // the status bar, for a while

  doc::Library library_;
  doc::Session session_;
  std::function<doc::Readiness()> check_;
  std::unique_ptr<qtui::Prompt> own_prompt_;
  qtui::Prompt* prompt_;
  doc::Readiness ready_;
  int busy_ = 0;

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
  QPushButton* retry_;
  std::map<commands::Command, QAction*> actions_;
  QTimer refresh_timer_;
  FileFlow files_;
  RunFlow runs_;
  ExportFlow exports_;
  qtui::Background background_;  // last: gone first, its work waited for
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_WINDOW_WINDOW_H_
