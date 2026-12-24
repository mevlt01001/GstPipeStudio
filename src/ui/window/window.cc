// window.cc – see window.h.
// SPDX-License-Identifier: MIT
#include "ui/window/window.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <QAction>
#include <QActionGroup>
#include <QCloseEvent>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QList>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QPoint>
#include <QPushButton>
#include <QSizePolicy>
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QString>
#include <QTabBar>
#include <QTabWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include <Qt>

#include "commands/commands.h"
#include "doc/backups/backups.h"
#include "doc/environment/environment.h"
#include "doc/library/library.h"
#include "doc/session/session.h"
#include "doc/support/support.h"
#include "doc/templates/templates.h"
#include "engine/api/api.h"
#include "forge/store/store.h"
#include "forge/trial/trial.h"
#include "forge/workshop/workshop.h"
#include "model/catalog/catalog.h"
#include "model/padkey/padkey.h"
#include "os/toolchain/toolchain.h"
#include "qtui/frame.h"
#include "qtui/prompt.h"
#include "qtui/splitter.h"
#include "qtui/theme.h"
#include "ui/aiguest/aiguest.h"
#include "ui/canvas/canvas.h"
#include "ui/document/document.h"
#include "ui/drawer/elementlist.h"
#include "ui/drawer/propertyform.h"
#include "ui/elementflow/elementflow.h"
#include "ui/elementstudio/elementstudio.h"
#include "ui/explorer/explorer.h"
#include "ui/fileflow/fileflow.h"
#include "ui/help/help.h"
#include "ui/history/history.h"
#include "ui/palette/palette.h"
#include "ui/panes/logpane.h"
#include "ui/settings/settings.h"
#include "ui/sidebar/sidebar.h"
#include "ui/topbar/topbar.h"

namespace gps::ui {
namespace {

using commands::Command;

QLabel* Title(const char* text) {  // a pane's name, over it
  auto* title = new QLabel(text);
  title->setObjectName("PaneTitle");
  return title;
}

constexpr int kSayMs = 6000;
constexpr int kCenterWidth = 480;   // a pipeline's tab, at least
constexpr int kAiName = 40;         // letters of a client's name
constexpr std::size_t kRecent = 8;  // files of File > Open Recent

QString Q(const std::string& text) { return QString::fromStdString(text); }

}  // namespace

Window::Window(engine::Engine& engine, Folders folders,
               std::function<doc::Readiness()> check, qtui::Prompt* prompt)
    : library_(engine),
      folders_(std::move(folders)),
      check_(std::move(check)),
      own_prompt_(prompt ? nullptr : new qtui::DialogPrompt(this)),
      prompt_(prompt ? prompt : own_prompt_.get()),
      elements_(new ElementList),
      properties_(new PropertyForm),
      tabs_(new QTabWidget),
      explorer_(new Explorer(
          *prompt_,
          {folders_.projects, folders_.trash, folders_.project_location,
           [this](const std::string& path) {
             return std::ranges::any_of(Documents(),
                                        [&path](const Document* d) {
                                          return d->session().path() == path;
                                        });
           }})),
      history_(new HistoryPane),
      side_(new SideBar),
      inspector_(new QWidget),
      menus_(new QMenuBar),
      center_(new QStackedWidget),
      not_ready_(new QLabel),
      status_(new QLabel),
      cancel_(new QPushButton("Cancel")),
      retry_(new QPushButton("Retry")),
      ai_(new QLabel),
      custom_(
          library_, *prompt_, background_, folders_.elements,
          {.busy = [this](int change) { Busy(change); },
           .say = [this](const std::string& text) { Say(text); },
           .log = [this](const std::string& id) -> LogPane& {
             for (const ElementStudio* studio : Studios()) {
               if (studio->id() == id) return studio->output();
             }
             return document().log();
           },
           .installed =
               [this] {
                 ListElements();
                 for (Document* d : Documents()) d->ReadCatalog();
               },
           .open = [this](const std::string& id) { OpenStudio(id); },
           .built =
               [this](const std::string& id, const forge::BuildReport& report) {
                 for (ElementStudio* studio : Studios()) {
                   if (studio->id() == id) studio->Built(report);
                 }
               },
           .tried =
               [this](const std::string& id, const forge::Trial& trial) {
                 for (ElementStudio* studio : Studios()) {
                   if (studio->id() == id) studio->Tried(trial);
                 }
               }}) {
  help_ = new Help(
      folders_.help,
      {.pipeline = [this](doc::SupportInfo& info) { Describe(info); },
       .lacking =
           [this] {
             return doc::Lacking(factories_, os::CanBuild({"gstreamer-1.0"}));
           },
       .gstreamer = [this] { return ready_.text; }},
      *menus_, this);
  connect(help_, &Help::ExampleWanted, this,
          [this](const std::string& path) { Target().files().OpenCopy(path); });
  BuildMenus();
  Lay();
  Connect();
  refresh_timer_.setSingleShot(true);
  connect(&refresh_timer_, &QTimer::timeout, this, [this] { RefreshNow(); });
  if (!folders_.backups.empty()) backups_.emplace(folders_.backups);
  AddDocument();  // the backups first: every tab's work is backed up
  if (backups_) {
    for (const doc::Backup& backup : backups_->TakeLeft()) {
      Target().Restore(backup);
    }
  }
  if (!folders_.ai_socket.empty()) {
    guest_ = std::make_unique<AiGuest>(
        folders_.ai_socket,
        AiGuest::Window{.front = [this]() -> Document& { return document(); },
                        .open = [this](const std::string& path) { Open(path); },
                        .reread =
                            [this] {
                              library_.Refresh();
                              ListElements();
                              for (Document* d : Documents()) d->ReadCatalog();
                            }});
    connect(guest_.get(), &AiGuest::Did, this,
            [this](const std::string& who, const std::string& what) {
              ShowAi(who, what);
            });
  }
  ai_action_->setVisible(guest_ != nullptr);
  RefreshNow();
}

Window::~Window() {
  guest_.reset();               // nobody comes in any more
  custom_.Cancel();             // not waited for long
  tabs_->disconnect(this);      // no current tab while they go
  while (tabs_->count() > 0) {  // each one's work ended before the rest goes
    QWidget* tab = tabs_->widget(0);
    tabs_->removeTab(0);
    delete tab;
  }
}

void Window::Start() {
  ready_ = {false, "Checking GStreamer…"};
  auto answer = std::make_shared<doc::Readiness>();
  Busy(+1);
  background_.Run([this, answer] { *answer = check_(); },
                  [this, answer] {
                    Busy(-1);
                    ready_ = *answer;
                    not_ready_->setText(Q(ready_.text));
                    center_->setCurrentIndex(ready_.ready ? 0 : 1);
                    if (!ready_.ready) return;
                    library_.Refresh();  // what was asked before it was ready
                    ListElements();
                    for (Document* d : Documents()) d->Opened();
                  });
}

void Window::ShowRecent(const std::vector<std::string>& paths) {
  recent_ = paths;
  recent_menu_->clear();
  for (const std::string& path : recent_) {
    QAction* a = recent_menu_->addAction(Q(path).replace("&", "&&"));
    connect(a, &QAction::triggered, this, [this, p = path] { Open(p); });
  }
  recent_menu_->setEnabled(!recent_.empty());
}

void Window::Remember(const std::string& path) {
  if (path.empty() || (!recent_.empty() && recent_[0] == path)) return;
  std::vector<std::string> paths = {path};
  for (const std::string& p : recent_) {
    if (p != path && paths.size() < kRecent) paths.push_back(p);
  }
  ShowRecent(paths);
  emit RecentChanged(recent_);
}

void Window::LetAi(bool on) {
  if (!guest_) return;
  std::optional<std::string> why;
  if (on) {
    why = guest_->Start();
    if (why) Say("AI clients cannot work here: " + *why);
  } else {
    guest_->Stop();
    ai_->hide();
  }
  ai_action_->setChecked(on && !why);
}

void Window::ShowAi(const std::string& who, const std::string& what) {
  const QString name = Q(who).left(kAiName);
  ai_->setText("AI: " + name);
  ai_->show();
  if (what.empty()) return;
  ai_->setToolTip(name + " works on the document in front. Last: " + Q(what) +
                  ".\nCtrl+Z takes a change back; View > Let AI Clients Work "
                  "Here ends it");
  Say(name.toStdString() + ": " + what);
}

void Window::ShowScheme(qtui::Scheme scheme) {
  schemes_.at(scheme)->setChecked(true);
}

void Window::Open(const std::string& path) {
  for (Document* d : Documents()) {
    if (d->session().path() == path) {
      tabs_->setCurrentWidget(d);
      return;
    }
  }
  Target().files().Open(path);
}

bool Window::idle() const {
  if (busy_ > 0 || refresh_timer_.isActive()) return false;
  const auto idle = [](const auto* tab) { return tab->idle(); };
  return std::ranges::all_of(Documents(), idle) &&
         std::ranges::all_of(Studios(), idle);
}

QAction* Window::action(Command command) const { return actions_.at(command); }

std::vector<Document*> Window::Documents() const {
  std::vector<Document*> all;
  for (int i = 0; i < tabs_->count(); ++i) {
    if (auto* d = qobject_cast<Document*>(tabs_->widget(i))) all.push_back(d);
  }
  return all;
}

std::vector<ElementStudio*> Window::Studios() const {
  std::vector<ElementStudio*> all;
  for (int i = 0; i < tabs_->count(); ++i) {
    if (auto* s = qobject_cast<ElementStudio*>(tabs_->widget(i))) {
      all.push_back(s);
    }
  }
  return all;
}

ElementStudio* Window::studio() const {
  return qobject_cast<ElementStudio*>(tabs_->currentWidget());
}

void Window::closeEvent(QCloseEvent* event) {
  for (ElementStudio* studio : Studios()) {
    if (studio->unwritten()) tabs_->setCurrentWidget(studio);
    if (!studio->AskLeave()) {
      event->ignore();
      return;
    }
  }
  for (Document* d : Documents()) {
    if (backups_) {  // asks nothing
      d->KeepBackup();
      continue;
    }
    tabs_->setCurrentWidget(d);  // the one asked about is shown
    if (!d->AskDiscard()) {
      event->ignore();
      return;
    }
  }
  for (Document* d : Documents()) d->End();
  event->accept();
}

// ---- the panels and what they say

void Window::Lay() {
  resize(1280, 800);
  setMinimumSize(760, 480);  // the top bar's buttons always fit
  qtui::Frameless(this);
  setMenuWidget(
      new TopBar(menus_, {actions_[Command::kUndo], actions_[Command::kRedo],
                          palette_action_, actions_[Command::kValidate],
                          actions_[Command::kStop], actions_[Command::kRun]}));

  side_->Add("⊞", "ELEMENTS", "Elements and templates", elements_);
  side_->Add("▤", "PROJECT", "Projects: a folder's pipelines", explorer_);
  side_->Add("◷", "HISTORY", "Earlier versions of this pipeline", history_);

  // The middle: the tabs, or why GStreamer is not ready.
  auto* retry_page = new QWidget;
  auto* retry_layout = new QVBoxLayout(retry_page);
  not_ready_->setWordWrap(true);
  not_ready_->setAlignment(Qt::AlignCenter);
  retry_layout->addStretch();
  retry_layout->addWidget(not_ready_);
  retry_layout->addWidget(retry_, 0, Qt::AlignCenter);
  retry_layout->addStretch();
  // Not in document mode: that draws a line over the corner.
  tabs_->setTabsClosable(true);
  tabs_->setMovable(true);
  tabs_->setObjectName("Documents");
  auto* more = new QToolButton;
  more->setObjectName("NewTab");
  more->setText("+");
  more->setToolTip("A new pipeline, in a tab of its own (Ctrl+N)");
  more->setAccessibleName("New tab");
  connect(more, &QToolButton::clicked, this, [this] { Do(Command::kNew); });
  tabs_->setCornerWidget(more, Qt::TopRightCorner);
  center_->setObjectName("Center");
  center_->addWidget(tabs_);
  center_->addWidget(retry_page);

  // Right: the inspector, what is chosen.
  inspector_->setObjectName("Inspector");
  auto* inspector_layout = new QVBoxLayout(inspector_);
  inspector_layout->setContentsMargins(12, 10, 12, 8);
  inspector_layout->addWidget(Title("INSPECTOR"));
  inspector_layout->addWidget(properties_);
  inspector_->setMinimumWidth(180);

  panes_ = new qtui::Splitter(Qt::Horizontal);
  panes_->addWidget(side_);
  panes_->addWidget(center_);
  panes_->addWidget(inspector_);
  panes_->setStretchFactor(1, 1);
  panes_->setSizes({240, 720, 300});
  auto* whole = new QWidget;
  auto* whole_layout = new QHBoxLayout(whole);
  whole_layout->setContentsMargins(0, 0, 0, 0);
  whole_layout->setSpacing(0);
  whole_layout->addWidget(side_->rail());
  whole_layout->addWidget(panes_, 1);
  setCentralWidget(whole);
  palette_ = new CommandPalette(this);
  ai_->setObjectName("Ai");
  ai_->setTextFormat(Qt::PlainText);
  ai_->hide();
  statusBar()->addPermanentWidget(ai_);
  statusBar()->addPermanentWidget(status_);
  statusBar()->addPermanentWidget(cancel_);
  // Its place is kept: the canvas does not move when a validation starts.
  QSizePolicy keep = cancel_->sizePolicy();
  keep.setRetainSizeWhenHidden(true);
  cancel_->setSizePolicy(keep);
}

void Window::Connect() {
  connect(retry_, &QPushButton::clicked, this, [this] { Start(); });
  connect(cancel_, &QPushButton::clicked, this, [this] {
    document().Cancel();
    custom_.Cancel();
  });
  connect(tabs_, &QTabWidget::currentChanged, this,
          [this](int index) { Current(index); });
  connect(tabs_, &QTabWidget::tabCloseRequested, this, [this](int index) {
    tabs_->setCurrentIndex(index);
    Do(Command::kCloseTab);
  });
  connect(
      elements_, &ElementList::FactoryAdded, this,
      [this](const std::string& factory) { document().AddFactory(factory); });
  connect(elements_, &ElementList::TemplateAdded, this,
          [this](const std::string& name) { document().AddTemplate(name); });
  connect(side_, &SideBar::Changed, this, [this] { ShowHistory(); });
  connect(explorer_, &Explorer::OpenWanted, this,
          [this](const std::string& path) { Open(path); });
  connect(explorer_, &Explorer::Said, this,
          [this](const std::string& text) { Say(text); });
  connect(history_, &HistoryPane::Wanted, this,
          [this](const std::string& version, const QString& when) {
            document().BackTo(version, when.toStdString());
          });
  connect(properties_, &PropertyForm::Changed, this,
          [this](const std::string& property,
                 const std::optional<std::string>& value) {
            document().SetProperty(property, value);
          });
  connect(properties_, &PropertyForm::ParameterWanted, this,
          [this](const std::string& property) {
            document().AddParameter(property);
          });
  connect(
      properties_, &PropertyForm::ParameterUnwanted, this,
      [this](const std::string& name) { document().RemoveParameter(name); });
  connect(properties_, &PropertyForm::CapsChanged, this,
          [this](const std::string& caps) { document().SetCaps(caps); });
  connect(properties_, &PropertyForm::SinkPadChanged, this,
          [this](const std::string& property,
                 const std::optional<std::string>& value) {
            document().SetSinkPadProperty(property, value);
          });
}

// ---- menus

void Window::BuildMenus() {
  for (Command c : commands::All()) {
    const commands::CommandText text = commands::TextOf(c);
    auto* a = new QAction(Q(std::string(text.text)), this);
    a->setShortcuts(QKeySequence::listFromString(Q(std::string(text.keys))));
    connect(a, &QAction::triggered, this, [this, c] { Do(c); });
    actions_[c] = a;
  }
  QMenu* file = menus_->addMenu("&File");
  for (Command c : {Command::kNew, Command::kOpen, Command::kSave,
                    Command::kSaveAs, Command::kSaveTemplate}) {
    file->addAction(actions_[c]);
  }
  recent_menu_ = new QMenu("Open &Recent", this);
  file->insertMenu(actions_[Command::kSave], recent_menu_);
  ShowRecent({});
  file->addSeparator();
  file->addAction(actions_[Command::kNewProject]);
  file->addAction(actions_[Command::kOpenProject]);
  file->addSeparator();
  file->addAction(actions_[Command::kImport]);
  file->addAction(actions_[Command::kExport]);
  file->addSeparator();
  file->addAction(actions_[Command::kCloseTab]);
  file->addAction(actions_[Command::kQuit]);
  QMenu* edit = menus_->addMenu("&Edit");
  for (Command c : {Command::kUndo, Command::kRedo}) {
    edit->addAction(actions_[c]);
  }
  edit->addSeparator();
  for (Command c : {Command::kCut, Command::kCopy, Command::kPaste,
                    Command::kDuplicate, Command::kDelete}) {
    edit->addAction(actions_[c]);
  }
  edit->addSeparator();
  edit->addAction(actions_[Command::kSelectAll]);
  edit->addSeparator();
  edit->addAction(actions_[Command::kSettings]);
  QMenu* pipeline = menus_->addMenu("&Pipeline");
  for (Command c : {Command::kValidate, Command::kRun, Command::kStop}) {
    pipeline->addAction(actions_[c]);
  }
  QMenu* custom = menus_->addMenu("E&lements");
  for (Command c :
       {Command::kNewElement, Command::kOpenElement, Command::kBuildElement}) {
    custom->addAction(actions_[c]);
  }
  BuildView(menus_->addMenu("&View"));
  QMenu* help = menus_->addMenu("&Help");
  for (Command c : {Command::kGuide, Command::kExample, Command::kShortcuts,
                    Command::kMissing, Command::kReport, Command::kLicenses,
                    Command::kAbout}) {
    help->addAction(actions_[c]);
  }
  help->insertSeparator(actions_[Command::kMissing]);
  help->insertSeparator(actions_[Command::kLicenses]);
  // Delete on the canvas is the canvas's own key.
  actions_[Command::kDelete]->setShortcutContext(Qt::WidgetShortcut);
}

void Window::BuildView(QMenu* view) {
  palette_action_ = view->addAction("Command &Palette…");
  palette_action_->setShortcut(QKeySequence("Ctrl+K"));
  connect(palette_action_, &QAction::triggered, this,
          [this] { OpenPalette(); });
  view->addAction(actions_[Command::kHistory]);
  view->addSeparator();
  QMenu* theme = view->addMenu("&Theme");
  auto* group = new QActionGroup(this);
  for (const auto& [scheme, text] :
       {std::pair{qtui::Scheme::kSystem, "&System"},
        std::pair{qtui::Scheme::kDark, "&Dark"},
        std::pair{qtui::Scheme::kLight, "&Light"}}) {
    QAction* a = theme->addAction(text);
    a->setCheckable(true);
    group->addAction(a);
    connect(a, &QAction::triggered, this, [this, s = scheme] {
      qtui::Apply(s);
      emit SchemeChosen(s);
    });
    schemes_[scheme] = a;
  }
  schemes_[qtui::Scheme::kSystem]->setChecked(true);
  ai_action_ = view->addAction("Let AI &Clients Work Here");
  ai_action_->setCheckable(true);
  ai_action_->setToolTip(
      "Claude Code and others, through gps-mcp, change the pipeline in front; "
      "each change can be undone");
  connect(ai_action_, &QAction::triggered, this, [this](bool on) {
    LetAi(on);
    emit AiLet(on);
  });
  view->addSeparator();
  const auto add = [&](const char* text, const char* keys, auto does) {
    QAction* a = view->addAction(text);
    a->setShortcuts(QKeySequence::listFromString(keys));
    connect(a, &QAction::triggered, this, does);
  };
  add("Zoom &In", "Ctrl+=; Ctrl++", [this] { canvas().ZoomBy(+1); });
  add("Zoom &Out", "Ctrl+-", [this] { canvas().ZoomBy(-1); });
  add("&Actual Size", "Ctrl+0", [this] { canvas().Zoom(1); });
  add("&Fit the Pipeline", "Ctrl+9", [this] { canvas().Fit(); });
  view->addAction(actions_[Command::kArrange]);
  view->addSeparator();
  const auto step = [this](int by) {
    const int count = tabs_->count();
    tabs_->setCurrentIndex((tabs_->currentIndex() + by + count) % count);
  };
  add("&Next Tab", "Ctrl+Tab; Ctrl+PgDown", [step] { step(+1); });
  add("P&revious Tab", "Ctrl+Shift+Tab; Ctrl+PgUp", [step] { step(-1); });
}

void Window::Do(Command command) {
  RefreshNow();  // a key may come before the menus were refreshed
  if (!action(command)->isEnabled()) return;
  switch (command) {
    case Command::kNew:
      AddDocument()->Opened();
      break;
    case Command::kOpen:
      if (const auto path = prompt_->AskOpenPath()) Open(*path);
      break;
    case Command::kNewProject:
    case Command::kOpenProject:
      if (command == Command::kNewProject ? explorer_->NewProject()
                                          : explorer_->OpenProject()) {
        tabs_->setCurrentWidget(document_);  // a studio's has no panels
        side_->Show(explorer_);
      }
      break;
    case Command::kHistory:
      side_->Show(history_);
      break;
    case Command::kSettings:
      OpenSettings();
      break;
    case Command::kGuide:
    case Command::kExample:
    case Command::kShortcuts:
    case Command::kMissing:
    case Command::kReport:
    case Command::kLicenses:
    case Command::kAbout:
      help_->Do(command);
      break;
    case Command::kImport:
      Import();
      break;
    case Command::kCloseTab:
      if (ElementStudio* element = studio()) {
        Close(element);
      } else {
        Close(&document());
      }
      break;
    case Command::kNewElement:
      custom_.New();
      break;
    case Command::kOpenElement:
      custom_.Open();
      break;
    case Command::kBuildElement:
      if (ElementStudio* element = studio()) {  // the one in front
        element->Build();
      } else {
        custom_.Build();
      }
      break;
    case Command::kQuit:
      close();
      break;
    default:
      if (ElementStudio* element = studio();
          element != nullptr && command != Command::kStop) {
        if (command == Command::kSave) element->Write();
        if (command == Command::kUndo) element->Undo();
        if (command == Command::kRedo) element->Redo();
      } else {
        document().Do(command);
      }
      break;
  }
  Refresh();
}

void Window::Refresh() {
  if (!refresh_timer_.isActive()) refresh_timer_.start(0);
}

void Window::RefreshNow() {
  Document& d = document();
  Remember(d.session().path());
  explorer_->Follow(d.session().path());
  commands::State s;
  s.engine_ready = ready_.ready;
  s.building = custom_.building();
  d.Fill(s);  // busy: its own work; the window's is on the catalog
  ElementStudio* element = studio();
  if (element != nullptr) {
    s.in_studio = true;
    s.can_undo = element->CanUndo();
    s.can_redo = element->CanRedo();
    s.empty = true;  // of a pipeline there is nothing to say
  }
  for (ElementStudio* each : Studios()) each->SetBuilding(s.building);
  for (const auto& [command, a] : actions_) {
    const std::string why = commands::WhyOff(command, s);
    a->setEnabled(why.empty());
    const std::string tip(commands::TextOf(command).tip);
    a->setToolTip(!why.empty()   ? Q(why)
                  : !tip.empty() ? Q(tip)
                                 : a->text().remove('&'));
  }
  // The panels that edit follow the editing rule (Delete's, but for the
  // selection).
  commands::State editing = s;
  editing.has_selection = true;
  const bool can_edit = commands::WhyOff(Command::kDelete, editing).empty();
  d.canvas().setEnabled(can_edit || s.validating || s.running);
  d.canvas().Flow(s.running);
  elements_->setEnabled(can_edit && ready_.ready);
  properties_->setEnabled(can_edit);

  const auto show = [this](QWidget* tab, const std::string& name, bool changed,
                           const std::string& path) {
    const int i = tabs_->indexOf(tab);
    tabs_->setTabText(i, Q(name + (changed ? " ●" : "")));
    tabs_->setTabToolTip(i, Q(path));
  };
  for (Document* tab : Documents()) {
    show(tab, tab->name(), tab->session().modified(), tab->session().path());
  }
  for (ElementStudio* tab : Studios()) {
    show(tab, tab->name(), tab->unwritten(), "The custom element " + tab->id());
  }
  setWindowTitle(tabs_->tabText(tabs_->currentIndex()) + " — GstPipeStudio");
  const bool exporting = d.exporting();
  status_->setText(Q(s.running             ? "Running…"
                     : d.ValidatingLong()  ? "Validating… an element is still "
                                             "starting. One that loads a "
                                             "model takes minutes the first "
                                             "time"
                     : s.validating        ? "Validating…"
                     : exporting           ? "Exporting…"
                     : s.building          ? "Building the custom element…"
                     : s.busy || busy_ > 0 ? "Working…"
                                           : ready_.text));
  cancel_->setVisible(s.validating || exporting || s.building);
  static_cast<TopBar*>(menuWidget())
      ->ShowState(s, static_cast<int>(d.session().graph().elements().size()));
}

// ---- the tabs

Document* Window::AddDocument() {
  auto* d = new Document({library_, folders_.template_libraries, *prompt_,
                          folders_.packaging, *properties_,
                          [this] { return ready_.ready; },
                          backups_ ? &*backups_ : nullptr, folders_.projects});
  int number = 1;  // the first no other unnamed one has
  const std::vector<Document*> open = Documents();
  while (std::ranges::any_of(open, [number](const Document* each) {
    return each->session().path().empty() && each->Number() == number;
  })) {
    ++number;
  }
  d->set_number(number);
  connect(d, &Document::OwnWanted, this, [this] { Do(Command::kNewElement); });
  connect(d, &Document::StateChanged, this, [this] { Refresh(); });
  connect(d, &Document::Said, this,
          [this](const std::string& text) { Say(text); });
  connect(d, &Document::FileChanged, this, [this] {
    ListElements();
    ShowHistory();  // a save went over what was there
  });
  connect(d, &Document::TemplatesChanged, this, [this] {
    ListElements();
    for (Document* each : Documents()) each->ReadTemplates();
  });
  connect(d, &Document::OpenWanted, this,
          [this](const std::string& path) { Open(path); });
  connect(d, &Document::FollowWanted, this,
          [this](const std::string& box, const std::string& pad) {
            AskNext(box, pad);
          });
  connect(d, &Document::MenuWanted, this,
          [this](const QPoint& at) { ShowMenu(at); });
  connect(d, &Document::RunEnded, this,
          [this] { statusBar()->clearMessage(); });  // "Stopping…"
  AddTab(d, Q(d->name()));
  return d;
}

void Window::AddTab(QWidget* tab, const QString& name) {
  const int index = tabs_->addTab(tab, name);
  auto* close = new QToolButton;  // the scheme's, not the style's icon
  close->setObjectName("TabClose");
  close->setText("×");
  close->setToolTip("Close");
  connect(close, &QToolButton::clicked, this,
          [this, tab] { emit tabs_->tabCloseRequested(tabs_->indexOf(tab)); });
  tabs_->tabBar()->setTabButton(index, QTabBar::RightSide, close);
  tabs_->setCurrentIndex(index);
}

void Window::OpenStudio(const std::string& id) {
  for (ElementStudio* studio : Studios()) {
    if (studio->id() == id) {
      tabs_->setCurrentWidget(studio);
      return;
    }
  }
  auto* studio =
      new ElementStudio({custom_.workshop(), background_, *prompt_}, id);
  connect(studio, &ElementStudio::StateChanged, this, [this] { Refresh(); });
  connect(studio, &ElementStudio::BuildWanted, this,
          [this, studio] { custom_.Build(studio->id()); });
  connect(studio, &ElementStudio::UseWanted, this,
          [this, studio] { Use(studio->id()); });
  AddTab(studio, Q(studio->name()));
}

void Window::Close(ElementStudio* studio) {
  if (!studio->AskLeave()) return;
  tabs_->removeTab(tabs_->indexOf(studio));
  studio->deleteLater();  // it may be its own button that asked
  Refresh();
}

void Window::ShowSides() {
  const bool pipeline = studio() == nullptr;
  const bool was = !inspector_->isHidden();
  if (was && !pipeline) sides_ = panes_->saveState();
  // An element's tab behind a pipeline's asks for no room.
  center_->setMinimumWidth(pipeline ? kCenterWidth : 0);
  side_->SetOff(!pipeline);
  inspector_->setVisible(pipeline);
  if (!was && pipeline) panes_->restoreState(sides_);  // as wide as before
}

Document& Window::Target() {
  if (document_ != nullptr && document().untouched() && document().idle()) {
    tabs_->setCurrentWidget(document_);
    return document();
  }
  return *AddDocument();
}

void Window::Import() {
  const bool fresh = !(document().untouched() && document().idle());
  Document& d = Target();
  // Nothing asked for: the tab made for it goes.
  if (!d.files().Import() && fresh) Close(&d);
}

void Window::Close(Document* document) {
  if (!document->AskDiscard()) return;
  document->DropBackup();
  document->End();
  if (Documents().size() == 1) AddDocument()->Opened();  // never none
  tabs_->removeTab(tabs_->indexOf(document));
  if (document_ == document) {  // an element's tab is in front now
    document_ = Documents().front();
    document_->SetCurrent(true);
  }
  delete document;
  Refresh();
}

void Window::Current(int index) {
  if (index < 0) return;  // the last one went; another comes
  if (auto* d = qobject_cast<Document*>(tabs_->widget(index))) {
    document_ = d;
    for (Document* each : Documents()) each->SetCurrent(each == d);
    ListElements();  // the templates beside its file
    ShowHistory();
  }
  ShowSides();
  Refresh();
}

void Window::ListElements() {
  std::vector<std::string> templates;
  for (const doc::TemplateFile& t : document().session().TemplateFiles()) {
    templates.push_back(t.name);
  }
  templates_ = templates;
  if (!ready_.ready) {
    factories_.clear();
    elements_->Show({}, templates);
    return;
  }
  auto factories = std::make_shared<std::vector<model::FactoryEntry>>();
  Busy(+1);
  background_.Run([this, factories] { *factories = library_.Factories(); },
                  [this, factories, templates] {
                    Busy(-1);
                    factories_ = *factories;
                    elements_->Show(*factories, templates);
                  });
}

void Window::ShowHistory() {
  if (side_->Shows(history_)) history_->Show(document().session().path());
}

void Window::Use(const std::string& id) {
  for (const forge::Entry& e : custom_.Editable()) {
    if (e.spec.id == id) {
      Target().files().Begin(forge::ShowLaunch(e));
      return;
    }
  }
}

void Window::AskNext(const std::string& box, const std::string& pad) {
  const auto offer = document().OfferOf(box, pad);
  if (!offer) {
    Say("Nothing is known of " + box + "." + pad);
    return;
  }
  auto found =
      std::make_shared<std::variant<std::vector<std::string>, std::string>>();
  Busy(+1);
  background_.Run(
      [this, found, caps = *offer] { *found = library_.Compatible(caps); },
      [this, found, box, pad, asked = &document()] {
        Busy(-1);
        if (const auto* why = std::get_if<std::string>(&*found)) {
          Say(*why);
          return;
        }
        if (asked != &document() || studio() != nullptr) return;  // gone on
        std::map<std::string, const model::FactoryEntry*> known;
        for (const model::FactoryEntry& f : factories_) known[f.factory] = &f;
        std::vector<PaletteEntry> entries;
        for (const std::string& name :
             std::get<std::vector<std::string>>(*found)) {
          const auto f = known.find(name);
          entries.push_back({Q(name),
                             f == known.end() ? "" : Q(f->second->long_name),
                             "", "", [this, name, box, pad] {
                               document().AddAfter(name, box, pad, false);
                             }});
        }
        palette_->Open(std::move(entries),
                       Q("What comes after " + box + "? Type to search"));
      });
}

void Window::ShowMenu(const QPoint& at) {
  RefreshNow();  // what can be done with the selection
  auto* menu = new QMenu(this);
  menu->setAttribute(Qt::WA_DeleteOnClose);
  const Selection selection = canvas().selection();
  const bool can_edit = elements_->isEnabled();
  if (const auto* key = std::get_if<model::SrcPadKey>(&selection)) {
    QAction* between = menu->addAction("Put an element in between…");
    between->setEnabled(can_edit);
    connect(between, &QAction::triggered, this, [this, link = *key] {
      AskNext(link.element, model::PadText(link));
    });
  }
  if (!std::holds_alternative<std::monostate>(selection)) {
    if (!BoxesIn(selection).empty()) {
      for (Command c : {Command::kCut, Command::kCopy, Command::kDuplicate}) {
        menu->addAction(actions_[c]);
      }
    }
    menu->addAction(actions_[Command::kDelete]);
    menu->addSeparator();
  }
  menu->addAction(actions_[Command::kPaste]);
  QAction* add = menu->addAction("Add an element…");
  add->setEnabled(can_edit);
  connect(add, &QAction::triggered, this, [this] { OpenPalette(); });
  menu->addSeparator();
  for (Command c : {Command::kUndo, Command::kRedo}) {
    menu->addAction(actions_[c]);
  }
  menu->addSeparator();
  connect(menu->addAction("Zoom to fit"), &QAction::triggered, this,
          [this] { canvas().Fit(); });
  menu->addAction(actions_[Command::kArrange]);
  menu->addAction(actions_[Command::kValidate]);
  menu->addAction(actions_[Command::kRun]);
  menu->popup(at);
}

void Window::OpenSettings() {
  auto scheme = qtui::Scheme::kSystem;
  for (const auto& [s, action] : schemes_) {
    if (action->isChecked()) scheme = s;
  }
  auto* dialog = new SettingsDialog(scheme, ai_action_->isChecked(),
                                    folders_.clients, this);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  // The menu's own actions: one way in, whichever the user takes.
  connect(dialog, &SettingsDialog::SchemeChosen, this,
          [this](qtui::Scheme s) { schemes_.at(s)->trigger(); });
  connect(dialog, &SettingsDialog::AiLet, this, [this](bool on) {
    if (ai_action_->isChecked() != on) ai_action_->trigger();
  });
  dialog->open();
}

void Window::Describe(doc::SupportInfo& info) const {
  const auto& checked = session().validation();
  info.validation = !checked                          ? "not checked"
                    : checked->report.message.empty() ? "nothing wrong found"
                                                      : checked->report.message;
  std::istringstream log(document().log().text());
  for (std::string line; std::getline(log, line);) info.log.push_back(line);
  if (ready_.ready) {
    info.nvidia_elements = static_cast<int>(
        std::ranges::count_if(factories_, &model::FactoryEntry::nvidia));
  }
}

void Window::OpenPalette() {
  RefreshNow();  // what can run now
  std::vector<PaletteEntry> entries;
  for (Command c : commands::All()) {
    const QAction* a = actions_.at(c);
    entries.push_back({a->text().remove('&'), "Command",
                       a->shortcut().toString(QKeySequence::NativeText),
                       a->isEnabled() ? "" : a->toolTip(),
                       [this, c] { Do(c); }});
  }
  for (const auto& scheme : schemes_) {
    QAction* a = scheme.second;  // a name, not a binding: lambdas take it
    entries.push_back({"Theme: " + a->text().remove('&'), "View", "", "",
                       [a] { a->trigger(); }});
  }

  for (const forge::Entry& e : custom_.Editable()) {
    entries.push_back({"Edit " + Q(e.spec.id), "Custom element", "", "",
                       [this, id = e.spec.id] { OpenStudio(id); }});
  }

  const QString why =
      elements_->isEnabled() ? "" : "The pipeline cannot be edited now";
  for (const std::string& name : templates_) {
    entries.push_back({Q(name), "Template", "", why,
                       [this, name] { document().AddTemplate(name); }});
  }
  for (const model::FactoryEntry& f : factories_) {
    entries.push_back(
        {Q(f.factory),
         Q("Element" + (f.long_name.empty() ? "" : " · " + f.long_name) +
           (f.nvidia ? " · NVIDIA" : "")),
         "", why,
         [this, factory = f.factory] { document().AddFactory(factory); }});
  }
  palette_->Open(std::move(entries));
}

void Window::Busy(int change) {
  busy_ += change;
  Refresh();
}

void Window::Say(const std::string& text) {
  statusBar()->showMessage(Q(text), kSayMs);
}

}  // namespace gps::ui
