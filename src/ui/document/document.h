// document.h – one open document of the window: a tab.
// Secret: what a tab holds (the document, its canvas, and below them its
// problems, numbers and log), and how its flows are wired to it: ui.editflow
// changes it, ui.fileflow asks and writes its file, ui.runflow checks and runs
// it, ui.exportflow packages it; doc.view says what is shown. Its work off the
// GUI thread goes through its own qtui::Background: closing a tab waits for
// none of the others.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_DOCUMENT_DOCUMENT_H_
#define GPS_UI_DOCUMENT_DOCUMENT_H_

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <QObject>
#include <QPoint>
#include <QTimer>
#include <QWidget>

#include "commands/commands.h"
#include "doc/backups/backups.h"
#include "doc/hotexit/hotexit.h"
#include "doc/known/known.h"
#include "doc/library/library.h"
#include "doc/panechoice/panechoice.h"
#include "doc/remedy/remedy.h"
#include "doc/session/session.h"
#include "doc/standing/standing.h"
#include "doc/view/view.h"
#include "model/graph/graph.h"
#include "qtui/background.h"
#include "qtui/prompt.h"
#include "ui/canvas/canvas.h"
#include "ui/editflow/editflow.h"
#include "ui/exportflow/exportflow.h"
#include "ui/fileflow/fileflow.h"
#include "ui/runflow/runflow.h"
#include "ui/shareflow/shareflow.h"

namespace gps::ui {

class DiskNotice;
class Dock;
class Inspector;
class LivePane;
class LogPane;
class ProblemsPane;
class Stage;

class Document : public QWidget {
  Q_OBJECT

 public:
  // What every tab of a window shares; it outlives them.
  struct Shared {
    doc::Library& library;
    std::vector<std::string> template_libraries;  // absolute
    qtui::Prompt& prompt;
    ExportFlow::Folders packaging;
    std::function<bool()> engine_ready;
    doc::Backups* backups = nullptr;  // hot exit's; none: it is off
    const doc::KnownFiles& known;
    std::string projects;  // doc::Session's list of them
    std::function<doc::Own()> own = [] { return doc::Own(); };
    std::string home = "";  // the user's folder: private when a pipeline is
                            // given to others
  };
  explicit Document(Shared shared);
  Document(const Document&) = delete;
  Document& operator=(const Document&) = delete;
  ~Document() override;  // its export and import stopped, its run ended

  // Its commands: Save to Stop (not New, Open, Import, Close Tab, Quit).
  void Do(commands::Command command);
  // The commands' state of it: all but engine_ready.
  void Fill(commands::State& state) const;
  // How it is. state: what Fill made, and the window's; work: what else is at
  // work, or "".
  doc::Standing StandingFor(const commands::State& state,
                            const std::string& work) const;
  // A document is here: show it, check it at once unless it is held. look:
  // the user waits to hear what is wrong with it.
  void Opened(bool look = false);

  // The caps a src pad gives, for what can follow it (doc.view).
  std::optional<std::string> OfferOf(const std::string& box,
                                     const std::string& pad) const;

  // From the history: as an earlier version was; when: how it was shown.
  void BackTo(const std::string& version, const std::string& when);

  // From outside the window (an AI client): another state of it, as one step;
  // CanChange() first. A save that asks nothing: the string says why not.
  bool CanChange() const;  // nothing runs or is at work
  void Become(const model::Graph& graph);
  std::optional<std::string> SaveTo(const std::string& path, bool overwrite) {
    return files_.SaveTo(path, overwrite);
  }
  bool running() const { return runs_.running(); }
  int serial() const { return serial_; }  // no other tab ever has it

  bool AskDiscard() { return files_.AskDiscard(); }  // true: it may go
  // Hot exit: work not saved, back from its backup; the window quits (its
  // backup written now); the tab closes (its backup goes).
  void Restore(const doc::Backup& backup);
  bool KeepBackup();  // false: it could not be written
  void DropBackup();
  void End();     // its export stopped, its run ended: before it goes
  void Cancel();  // the strip's Cancel: a check, an export, an import
  // A template was saved: what refers to one is shown and checked again (not
  // while it runs).
  void ReadTemplates();
  // The catalog knows other factories: fetched, shown and checked again (not
  // while it runs).
  void ReadCatalog();
  std::string name() const;  // the file's, or "Untitled", "Untitled 2"
  // Which of the unnamed ones it is.
  int Number() const { return number_; }
  void set_number(int number) { number_ = number; }
  bool untouched() const;  // no file, no change: Open may take it
  bool idle() const;       // nothing off the GUI thread, nothing due
  bool exporting() const { return exports_.exporting(); }

  FileFlow& files() { return files_; }
  EditFlow& edits() { return edits_; }
  RunFlow& runs() { return runs_; }
  const doc::Session& session() const { return session_; }
  CanvasView& canvas() const { return *canvas_; }
  Inspector& inspector() const;
  DiskNotice& disk() const { return *disk_; }
  Dock& dock() const { return *dock_; }
  ProblemsPane& problems() const { return *problems_; }
  LivePane& live() const { return *live_; }
  LogPane& log() const { return *log_; }

 signals:
  void StateChanged();  // its name, its commands' state
  void Ticked();        // it runs: another second
  void Said(const std::string& text);
  void CancelWanted();
  void FileChanged();       // the templates beside it may be others
  void TemplatesChanged();  // one may have been saved
  void OpenWanted(const std::string& path);  // a reference's template
  void FollowWanted(const std::string& box, const std::string& pad);
  void OwnWanted();                      // an element of one's own
  void AskWanted();                      // an AI helper, about its problems
  void FileWanted();                     // a pipeline to open instead
  void Pasted(const std::string& text);  // a pipeline: a command or a link
  void RunEnded();
  void NothingCame();                     // the import begun here was given up
  void MenuWanted(const QPoint& global);  // of the canvas's selection

 private:
  void Lay();
  void Connect();
  void ConnectInspector();
  // Another state of it, not edited here: its elements asked for, then shown.
  void Replaced(std::function<void()> then);
  void Changed();  // after an edit, an undo or a redo
  void ShowDocument();
  void ShowSelection();
  bool IsEmpty() const;
  void Choose(const std::function<void(doc::PaneChoice&)>& what);
  void GoTo(const std::string& element);  // of the plan: a box, or in one
  void OpenTemplate(const std::string& box);
  void MendAndRun();  // what helps the run, then another one
  void Busy(int change);
  bool WriteBackup();  // false: it could not be
  void Know();         // the file may be started here from now on

  doc::Library& library_;
  qtui::Prompt& prompt_;
  doc::Session session_;
  const doc::KnownFiles& known_;
  std::function<doc::Own()> own_;  // the factories the user made
  int number_ = 1;
  int serial_;
  int busy_ = 0;
  std::optional<doc::Remedy> mending_;    // when the run that is stopped ends
  std::optional<doc::HotExit> hot_exit_;  // none: hot exit is off
  QTimer backup_timer_;                   // when its Write is due
  doc::PaneChoice pane_;

  DiskNotice* disk_;  // its file was changed by another program
  CanvasView* canvas_;
  Stage* stage_;
  Dock* dock_;
  ProblemsPane* problems_;
  LivePane* live_;
  LogPane* log_;
  FileFlow files_;
  EditFlow edits_;
  RunFlow runs_;
  ExportFlow exports_;
  ShareFlow shares_;
  qtui::Background background_;  // last: gone first, its work waited for
};

}  // namespace gps::ui

#endif  // GPS_UI_DOCUMENT_DOCUMENT_H_
