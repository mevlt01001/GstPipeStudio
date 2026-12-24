// window.h – the main window: menus, the drawer, the open documents' tabs.
// Secret: how the panels are laid out, which command is on (commands' rules
// from the window's and the current tab's state), which tab a file opens in,
// and when a tab or the window may close. A tab is a ui.document; the drawer
// and the menus act on the current one. Every engine call that waits goes
// through qtui::Background: the window never waits.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_WINDOW_WINDOW_H_
#define GPS_UI_WINDOW_WINDOW_H_

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <QByteArray>
#include <QMainWindow>
#include <QObject>
#include <QPoint>
#include <QTimer>

#include "commands/commands.h"
#include "doc/backups/backups.h"
#include "doc/environment/environment.h"
#include "doc/library/library.h"
#include "doc/session/session.h"
#include "forge/workshop/workshop.h"
#include "qtui/background.h"
#include "qtui/prompt.h"
#include "qtui/theme.h"
#include "ui/document/document.h"
#include "ui/elementflow/elementflow.h"
#include "ui/exportflow/exportflow.h"
#include "ui/help/help.h"
#include "ui/settings/settings.h"

class QCloseEvent;
class QLabel;
class QMenu;
class QMenuBar;
class QPushButton;
class QSplitter;
class QStackedWidget;
class QTabWidget;
class QWidget;

namespace gps::ui {

class AiGuest;
class CanvasView;
class CommandPalette;
class ElementList;
class ElementStudio;
class Explorer;
class HistoryPane;
class LogPane;
class MetricsPane;
class PropertyForm;
class SideBar;
class ValidationPane;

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
  void ShowScheme(qtui::Scheme scheme);
  // File > Open Recent, the last one first; the program kept them.
  void ShowRecent(const std::vector<std::string>& paths);

  // AI clients may work on the document in front, or not; View says which.
  void LetAi(bool on);

  // What tests and the program look at; the panes are the current tab's.
  bool idle() const;  // nothing runs in the background, no validation is due
  QAction* action(commands::Command command) const;
  QTabWidget& tabs() const { return *tabs_; }
  // The current tab, or, while that is an element's, the last one that was.
  Document& document() const { return *document_; }
  ElementStudio* studio() const;  // the current tab, or nullptr
  const doc::Session& session() const { return document().session(); }
  CanvasView& canvas() const { return document().canvas(); }
  ValidationPane& validation() const { return document().validation(); }
  LogPane& log() const { return document().log(); }
  MetricsPane& metrics() const { return document().metrics(); }
  ElementList& elements() const { return *elements_; }
  Explorer& explorer() const { return *explorer_; }
  HistoryPane& history() const { return *history_; }
  SideBar& side() const { return *side_; }
  PropertyForm& properties() const { return *properties_; }
  QAction* PaletteAction() const { return palette_action_; }  // Ctrl+K
  QAction* AiAction() const { return ai_action_; }
  QLabel* ai() const { return ai_; }
  QAction* SchemeAction(qtui::Scheme scheme) const {
    return schemes_.at(scheme);
  }

 signals:
  // View > Theme: it is on already; the program keeps the choice.
  void SchemeChosen(gps::qtui::Scheme scheme);
  void RecentChanged(const std::vector<std::string>& paths);
  void AiLet(bool on);  // the user chose; the program keeps it

 protected:
  void closeEvent(QCloseEvent* event) override;

 private:
  void Lay();  // the panels
  void BuildMenus();
  void Connect();  // what the panels say
  void Do(commands::Command command);
  void Refresh();  // menus, titles, status: soon, once
  void RefreshNow();

  std::vector<Document*> Documents() const;
  std::vector<ElementStudio*> Studios() const;
  void AddTab(QWidget* tab, const QString& name);  // made current
  void OpenStudio(const std::string& id);          // in its tab if it is open
  void Close(ElementStudio* studio);  // an unwritten script asked about
  void ShowSides();         // the element list and the inspector: a pipeline's
  Document* AddDocument();  // a new tab, made current
  Document& Target();       // where a file goes: untouched current, or new
  void Import();
  void Close(Document* document);  // its changes asked about first
  void Current(int index);         // the tab at index is now the current one
  void ListElements();
  void ShowHistory();  // of the document in front, while it is looked at
  // Asks what comes behind a src pad: the elements that can take what it gives.
  void AskNext(const std::string& box, const std::string& pad);
  void ShowMenu(const QPoint& at);  // of what is selected on the canvas
  // An element of one's own, in a pipeline that shows what it does.
  void Use(const std::string& id);
  void Remember(const std::string& path);  // the first of the recent ones
  void BuildView(QMenu* view);
  void OpenSettings();
  void Describe(doc::SupportInfo& info) const;  // for a report
  void OpenPalette();  // every command, theme, template and element
  void Busy(int change);
  void ShowAi(const std::string& who, const std::string& what);
  void Say(const std::string& text);  // the status bar, for a while

  doc::Library library_;
  Folders folders_;
  std::optional<doc::Backups> backups_;  // none: hot exit is off
  std::function<doc::Readiness()> check_;
  std::unique_ptr<qtui::Prompt> own_prompt_;
  qtui::Prompt* prompt_;
  doc::Readiness ready_;
  int busy_ = 0;
  std::vector<std::string> recent_;  // the last one first
  QMenu* recent_menu_ = nullptr;
  QSplitter* panes_ = nullptr;  // the list, the tabs, the inspector
  QByteArray sides_;            // their widths, while a studio hides them

  ElementList* elements_;
  PropertyForm* properties_;
  QTabWidget* tabs_;  // of Documents and ElementStudios
  Document* document_ = nullptr;
  Explorer* explorer_;
  HistoryPane* history_;
  SideBar* side_;  // the three on the left
  QWidget* inspector_;
  QMenuBar* menus_;  // in the top bar
  QStackedWidget* center_;
  QLabel* not_ready_;
  QLabel* status_;
  QPushButton* cancel_;
  QPushButton* retry_;
  std::map<commands::Command, QAction*> actions_;
  std::map<qtui::Scheme, QAction*> schemes_;  // View > Theme
  QAction* palette_action_ = nullptr;
  CommandPalette* palette_ = nullptr;
  // What the element list shows, for the palette too.
  std::vector<model::FactoryEntry> factories_;
  std::vector<std::string> templates_;
  QAction* ai_action_ = nullptr;  // View > Let AI Clients Work Here
  QLabel* ai_;                    // who came, and what it did last
  std::unique_ptr<AiGuest> guest_;
  Help* help_;
  QTimer refresh_timer_;
  ElementFlow custom_;           // custom elements
  qtui::Background background_;  // last: gone first, its work waited for
};

}  // namespace gps::ui

#endif  // GPS_UI_WINDOW_WINDOW_H_
