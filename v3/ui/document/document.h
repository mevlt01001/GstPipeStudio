// document.h – one open document of the window: a tab.
// Secret (C37, the window): what a tab holds (the document, its canvas, its
// validation, log and metrics), what an edit, a selection or a click on it
// becomes, and how its flows are wired to it: ui.fileflow asks and writes its
// file, ui.runflow validates and runs it, ui.exportflow packages it,
// doc.view says what is shown. Its work off the GUI thread goes through its
// own qtui::Background: closing a tab waits for none of the others.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_DOCUMENT_DOCUMENT_H_
#define GPS_V3_UI_DOCUMENT_DOCUMENT_H_

#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include <QObject>
#include <QPoint>
#include <QPointF>
#include <QTimer>
#include <QWidget>

#include "commands/commands.h"
#include "doc/arrangement/arrangement.h"
#include "doc/backups/backups.h"
#include "doc/editrules/editrules.h"
#include "doc/hotexit/hotexit.h"
#include "doc/library/library.h"
#include "doc/session/session.h"
#include "qtui/background.h"
#include "qtui/dragged.h"
#include "qtui/prompt.h"
#include "ui/canvas/canvas.h"
#include "ui/exportflow/exportflow.h"
#include "ui/fileflow/fileflow.h"
#include "ui/runflow/runflow.h"

class QTabWidget;

namespace gps::ui {

class DiskNotice;
class LogPane;
class MetricsPane;
class PropertyForm;
class ValidationPane;

class Document : public QWidget {
  Q_OBJECT

 public:
  // What every tab of a window shares; it outlives them.
  struct Shared {
    doc::Library& library;
    std::vector<std::string> template_libraries;  // absolute
    qtui::Prompt& prompt;
    ExportFlow::Folders packaging;
    PropertyForm& properties;  // shows the current tab's selection
    std::function<bool()> engine_ready;
    doc::Backups* backups = nullptr;  // hot exit's; none: it is off
    std::string projects;             // doc::Session's list of them
  };
  explicit Document(Shared shared);
  Document(const Document&) = delete;
  Document& operator=(const Document&) = delete;
  ~Document() override;  // its export stopped, its run ended

  // Its commands: Save to Stop (not New, Open, Import, Close Tab, Quit).
  void Do(commands::Command command);
  // The commands' state of it: all but engine_ready.
  void Fill(commands::State& state) const;
  void Opened();  // a document is here: show it, validate at once
  // Made the window's current tab (true), or not: the property form is the
  // current tab's.
  void SetCurrent(bool current);

  // From the window's drawer.
  // near: where it was dropped, in the scene.
  void AddFactory(const std::string& factory,
                  std::optional<QPointF> near = std::nullopt);
  void AddTemplate(const std::string& name);
  // Behind a src pad, linked, or into the link that is there (doc.editrules);
  // pad "": the one that can. or_alone: added also when it cannot be linked.
  void AddAfter(const std::string& factory, const std::string& box,
                const std::string& pad, bool or_alone);
  // The caps a src pad gives, for what can follow it (doc.view).
  std::optional<std::string> OfferOf(const std::string& box,
                                     const std::string& pad) const;
  void SetProperty(const std::string& property,
                   const std::optional<std::string>& value);
  // A property of the selection becomes one of the document's parameters; its
  // name is asked.
  void AddParameter(const std::string& property);
  void RemoveParameter(const std::string& name);
  void SetCaps(const std::string& caps);
  void SetSinkPadProperty(const std::string& property,
                          const std::optional<std::string>& value);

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
  void KeepBackup();
  void DropBackup();
  void End();     // its export stopped, its run ended: before it goes
  void Cancel();  // the status bar's Cancel: a validation, an export
  // A template was saved: what refers to one is shown and validated again
  // (not while it runs).
  void ReadTemplates();
  // The catalog knows other factories: fetched, shown and validated again (not
  // while it runs).
  void ReadCatalog();
  std::string name() const;  // the file's, or "Untitled", "Untitled 2"
  // Which of the unnamed ones it is.
  int Number() const { return number_; }
  void set_number(int number) { number_ = number; }
  bool untouched() const;  // no file, no change: Open may take it
  bool idle() const;       // nothing off the GUI thread, nothing due
  bool ValidatingLong() const { return runs_.ValidatingLong(); }
  bool exporting() const { return exports_.exporting(); }

  FileFlow& files() { return files_; }
  const doc::Session& session() const { return session_; }
  CanvasView& canvas() const { return *canvas_; }
  DiskNotice& disk() const { return *disk_; }
  ValidationPane& validation() const { return *validation_; }
  LogPane& log() const { return *log_; }
  MetricsPane& metrics() const { return *metrics_; }

 signals:
  void StateChanged();  // its name, its commands' state
  void Said(const std::string& text);
  void FileChanged();       // the templates beside it may be others
  void TemplatesChanged();  // one may have been saved
  void OpenWanted(const std::string& path);  // a reference's template
  void RunEnded();
  void FollowWanted(const std::string& box, const std::string& pad);
  void OwnWanted();                       // an element of one's own
  void MenuWanted(const QPoint& global);  // of the canvas's selection

 private:
  void Take(const qtui::Dragged& what, const Selection& on, QPointF at);
  // Another state of it, not edited here: its elements asked for, then shown.
  void Replaced(std::function<void()> then);
  void Undo();  // the last step: of the document, or a move
  void Redo();
  void Copy() const;
  void Paste();
  void Delete();
  // New boxes, selected: a copy of others.
  using Adding = std::function<std::variant<doc::Editor::Added, std::string>(
      doc::Editor&)>;
  void AddCopies(const Adding& add);

  using Change = std::function<doc::Why(doc::Editor&)>;

  void Lay();
  void Connect();
  doc::Why Put(const Change& change);  // why not: then nothing changed
  void Edit(const Change& change);     // the same, and says why not
  void Changed();                      // after an edit, an undo or a redo
  void ShowDocument();
  void ShowSelection();
  // Asks the catalog off the GUI thread for what is not kept yet, then then():
  // in the order asked, whichever answer comes first.
  void WithFactories(const std::vector<std::string>& factories,
                     std::function<void()> then);
  void RunReady();  // the waiting ones at the front whose answer is here
  void Busy(int change);
  void WriteBackup();

  doc::Library& library_;
  qtui::Prompt& prompt_;
  PropertyForm& properties_;
  doc::Session session_;
  doc::Arrangement arrangement_;  // where its boxes are
  int number_ = 1;
  int serial_;
  int busy_ = 0;
  bool current_ = false;
  struct Waiting {
    std::function<void()> then;
    bool ready = false;
  };
  std::deque<std::shared_ptr<Waiting>> waiting_;
  std::optional<doc::HotExit> hot_exit_;  // none: hot exit is off
  QTimer backup_timer_;                   // when its Write is due

  DiskNotice* disk_;  // its file was changed by another program
  CanvasView* canvas_;
  ValidationPane* validation_;
  LogPane* log_;
  MetricsPane* metrics_;
  QTabWidget* panes_;
  FileFlow files_;
  RunFlow runs_;
  ExportFlow exports_;
  qtui::Background background_;  // last: gone first, its work waited for
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_DOCUMENT_DOCUMENT_H_
