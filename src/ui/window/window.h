// window.h – the main window: what is open, a tab each, and what is around it.
// Secret: how the parts are put together (the bar on top, the panel on the
// left, the tabs), which command is on (commands' rules from the window's and
// the front tab's state), which tab a file opens in, and when a tab or the
// window may close. A tab is a ui.document or a ui.elementstudio. Every engine
// call that waits goes through qtui::Background: the window never waits.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_WINDOW_WINDOW_H_
#define GPS_UI_WINDOW_WINDOW_H_

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <QMainWindow>
#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QTimer>
#include <QWidget>

#include "commands/commands.h"
#include "doc/backups/backups.h"
#include "doc/environment/environment.h"
#include "doc/known/known.h"
#include "doc/library/library.h"
#include "doc/session/session.h"
#include "engine/api/api.h"
#include "forge/workshop/workshop.h"
#include "qtui/background.h"
#include "qtui/prompt.h"
#include "qtui/theme.h"
#include "ui/askflow/askflow.h"
#include "ui/document/document.h"
#include "ui/elementflow/elementflow.h"
#include "ui/exportflow/exportflow.h"
#include "ui/finder/finder.h"
#include "ui/help/help.h"
#include "ui/menus/menus.h"
#include "ui/settings/settings.h"
#include "ui/tabs/tabs.h"

class QAction;
class QCloseEvent;
class QLabel;
class QStackedWidget;
class QWidget;

namespace gps::ui {

class ActivityPane;
class AiGuest;
class Dock;
class ElementStudio;
class Explorer;
class HistoryPane;
class SideBar;
class TopBar;

class Window : public QMainWindow {
  Q_OBJECT

 public:
  struct Folders {                                // absolute
    std::vector<std::string> template_libraries;  // doc::Session's
    ExportFlow::Folders packaging;                // the kit, the plugins
    forge::WorkshopOptions elements;  // the custom elements' and the SDK
    std::string backups;        // hot exit's: "" asks before quitting instead
    std::string projects = "";  // the list of them; "": not remembered
    std::string trash = "";     // where a removed pipeline goes
    std::string project_location = "";  // where a first project is proposed
    std::string ai_socket = "";  // where AI clients come in; "": they cannot
    SettingsDialog::Clients clients = {};  // how one is connected
    Help::From help = {};
    std::string ai_activity = "";  // where what AI clients did is written
    std::string home = "";         // ui.document's
    std::function<bool()> ai_app = nullptr;       // ai::AppIsHere
    doc::KnownFiles known = doc::KnownFiles("");  // checked when opened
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
  // In its tab if it is open; else in the current tab when that is untouched,
  // or in a new one.
  void Open(const std::string& path);
  // The scheme View > Theme shows as chosen; it puts nothing on (the program
  // applied it).
  void ShowScheme(qtui::Scheme scheme) { menus_->ShowScheme(scheme); }
  // How large everything is drawn, in percent; no larger than that the window
  // still fits on the screen.
  void SetScale(int percent);
  // File > Open Recent, the last one first; the program kept them.
  void ShowRecent(const std::vector<std::string>& paths);

  // AI clients may work on the document in front, or not; View says which.
  void LetAi(bool on);

  // What tests and the program look at.
  bool idle() const;  // nothing runs in the background, no check is due
  QAction* action(commands::Command command) const {
    return menus_->action(command);
  }
  Menus& menus() const { return *menus_; }
  Tabs& tabs() const { return *tabs_; }
  // The current tab, or, while that is an element's, the last one that was.
  Document& document() const { return *document_; }
  ElementStudio* studio() const;  // the current tab, or nullptr
  Dock& dock() const;             // of the current tab
  const doc::Session& session() const { return document().session(); }
  Finder& finder() const { return *finder_; }
  Explorer& explorer() const { return *explorer_; }
  HistoryPane& history() const { return *history_; }
  ActivityPane& activity() const { return *activity_; }
  SideBar& side() const { return *side_; }
  TopBar& top() const { return *top_; }

 signals:
  // View > Theme: it is on already; the program keeps the choice.
  void SchemeChosen(gps::qtui::Scheme scheme);
  void RecentChanged(const std::vector<std::string>& paths);
  void ScaleChanged(int percent);  // the program keeps it
  void AiLet(bool on);             // the user chose; the program keeps it

 protected:
  void closeEvent(QCloseEvent* event) override;
  // Of every widget: Ctrl and the wheel, but over a pipeline, are the scale's.
  bool eventFilter(QObject* watched, QEvent* event) override;

 private:
  void Lay();
  void Connect();  // what the parts say
  void Do(commands::Command command);
  void Refresh();  // menus, titles, how it is: soon, once
  void RefreshNow();
  void ShowStanding();

  std::vector<Document*> Documents() const { return tabs_->All<Document>(); }
  std::vector<ElementStudio*> Studios() const;
  void OpenStudio(const std::string& id);  // in its tab if it is open
  void Close(ElementStudio* studio);       // an unwritten script asked about
  Document* AddDocument();                 // a new tab, made current
  Document& Target();  // where a file goes: untouched current, or new
  // Into a tab of its own; pasted: what to import, asked for otherwise.
  void Import(const std::optional<std::string>& pasted = std::nullopt);
  void Close(Document* document);  // its changes asked about first
  void Current(int index);         // the tab at index is now the current one
  void ReadElements();             // what there is to find
  void ReadEverything();           // the same, and in every pipeline
  void ReadTemplates();            // the kept ones, here and in every pipeline
  void ShowHistory();  // of the document in front, while it is looked at
  void ShowMenu(const QPoint& at);  // of what is selected on the canvas
  // An element of one's own, in a pipeline that shows what it does.
  void Use(const std::string& id);
  void Remember(const std::string& path);  // the first of the recent ones
  void OpenSettings();
  void AskAi();  // about the document in front and its problems
  void Describe(doc::SupportInfo& info) const;  // for a report
  void Busy(int change);
  void ShowAi(const std::string& who, const std::string& what);
  void Say(const std::string& text);  // in the strip, for a while
  // A part that is off for a moment has the keyboard again after it.
  void Let(QWidget& part, bool on);
  // What is in front can be changed now (Delete's rule, but for the
  // selection).
  bool CanEdit() const;
  commands::State State() const;

  doc::Library library_;
  Folders folders_;
  std::optional<doc::Backups> backups_;  // none: hot exit is off
  std::function<doc::Readiness()> check_;
  std::unique_ptr<qtui::Prompt> own_prompt_;
  qtui::Prompt* prompt_;
  doc::Readiness ready_;
  bool asking_ready_ = false;
  int turned_ = 0;  // of the wheel with Ctrl, not yet a notch
  int busy_ = 0;
  std::vector<std::string> recent_;  // the last one first
  QPointer<QWidget> had_keyboard_;   // in a part that is off now
  QPointer<QWidget> got_keyboard_;   // instead of it

  Menus* menus_;
  Tabs* tabs_;  // of Documents and ElementStudios
  Document* document_ = nullptr;
  Explorer* explorer_;
  HistoryPane* history_;
  ActivityPane* activity_;
  SideBar* side_;
  TopBar* top_;
  QStackedWidget* center_;
  QLabel* not_ready_;
  std::unique_ptr<AiGuest> guest_;
  Help* help_;
  QTimer refresh_timer_;
  ElementFlow custom_;  // custom elements
  AskFlow ask_;
  Finder* finder_;
  qtui::Background background_;  // last: gone first, its work waited for
};

}  // namespace gps::ui

#endif  // GPS_UI_WINDOW_WINDOW_H_
