// window.cc – see window.h.
// SPDX-License-Identifier: MIT
#include "ui/window/window.h"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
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
#include "doc/templates/templates.h"
#include "engine/api/api.h"
#include "model/catalog/catalog.h"
#include "qtui/frame.h"
#include "qtui/prompt.h"
#include "qtui/splitter.h"
#include "qtui/theme.h"
#include "ui/canvas/canvas.h"
#include "ui/document/document.h"
#include "ui/drawer/elementlist.h"
#include "ui/drawer/propertyform.h"
#include "ui/elementflow/elementflow.h"
#include "ui/fileflow/fileflow.h"
#include "ui/palette/palette.h"
#include "ui/panes/logpane.h"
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
      menus_(new QMenuBar),
      center_(new QStackedWidget),
      not_ready_(new QLabel),
      status_(new QLabel),
      cancel_(new QPushButton("Cancel")),
      retry_(new QPushButton("Retry")),
      custom_(library_, *prompt_, background_, folders_.elements,
              {.busy = [this](int change) { Busy(change); },
               .say = [this](const std::string& text) { Say(text); },
               .log = [this]() -> LogPane& { return document().log(); },
               .installed =
                   [this] {
                     ListElements();
                     for (int i = 0; i < tabs_->count(); ++i) {
                       static_cast<Document*>(tabs_->widget(i))->ReadCatalog();
                     }
                   }}) {
  BuildMenus();
  Lay();
  Connect();
  refresh_timer_.setSingleShot(true);
  connect(&refresh_timer_, &QTimer::timeout, this, [this] { RefreshNow(); });
  if (!folders_.backups.empty()) backups_.emplace(folders_.backups);
  AddDocument();  // the backups first: every tab's work is backed up
  if (backups_) {
    for (const doc::Backup& backup : backups_->List()) {
      Target().Restore(backup);
    }
  }
  RefreshNow();
}

Window::~Window() {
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
                    for (int i = 0; i < tabs_->count(); ++i) {
                      static_cast<Document*>(tabs_->widget(i))->Opened();
                    }
                  });
}

void Window::ShowScheme(qtui::Scheme scheme) {
  schemes_.at(scheme)->setChecked(true);
}

void Window::Open(const std::string& path) {
  for (int i = 0; i < tabs_->count(); ++i) {
    if (static_cast<Document*>(tabs_->widget(i))->session().path() == path) {
      tabs_->setCurrentIndex(i);
      return;
    }
  }
  Target().files().Open(path);
}

bool Window::idle() const {
  if (busy_ > 0 || refresh_timer_.isActive()) return false;
  for (int i = 0; i < tabs_->count(); ++i) {
    if (!static_cast<Document*>(tabs_->widget(i))->idle()) return false;
  }
  return true;
}

QAction* Window::action(Command command) const { return actions_.at(command); }

Document& Window::document() const {
  return *static_cast<Document*>(tabs_->currentWidget());
}

void Window::closeEvent(QCloseEvent* event) {
  for (int i = 0; backups_ && i < tabs_->count(); ++i) {  // asks nothing
    static_cast<Document*>(tabs_->widget(i))->KeepBackup();
  }
  for (int i = 0; !backups_ && i < tabs_->count(); ++i) {
    auto* d = static_cast<Document*>(tabs_->widget(i));
    tabs_->setCurrentIndex(i);  // the one asked about is shown
    if (!d->AskDiscard()) {
      event->ignore();
      return;
    }
  }
  for (int i = 0; i < tabs_->count(); ++i) {
    static_cast<Document*>(tabs_->widget(i))->End();
  }
  event->accept();
}

// ---- the panels and what they say

void Window::Lay() {
  resize(1280, 800);
  setMinimumSize(760, 480);  // the top bar's buttons always fit
  qtui::Frameless(this);
  setMenuWidget(new TopBar(menus_, palette_action_,
                           actions_[Command::kValidate],
                           actions_[Command::kStop], actions_[Command::kRun]));

  // Left: the rail and the element list it shows.
  auto* side = new QWidget;
  side->setObjectName("Side");
  auto* side_layout = new QVBoxLayout(side);
  side_layout->setContentsMargins(8, 10, 8, 8);
  side_layout->addWidget(Title("ELEMENTS"));
  side_layout->addWidget(elements_);
  auto* rail = new QWidget;
  rail->setObjectName("Rail");
  rail->setAttribute(Qt::WA_StyledBackground);
  rail->setFixedWidth(48);
  auto* rail_layout = new QVBoxLayout(rail);
  rail_layout->setContentsMargins(7, 8, 7, 8);
  auto* show_elements = new QToolButton;
  show_elements->setObjectName("RailButton");
  show_elements->setText("⊞");
  show_elements->setToolTip("Elements and templates");
  show_elements->setCheckable(true);
  show_elements->setChecked(true);
  connect(show_elements, &QToolButton::toggled, side, &QWidget::setVisible);
  rail_layout->addWidget(show_elements);
  rail_layout->addStretch();

  // The middle: the tabs, or why GStreamer is not ready.
  auto* retry_page = new QWidget;
  auto* retry_layout = new QVBoxLayout(retry_page);
  not_ready_->setWordWrap(true);
  not_ready_->setAlignment(Qt::AlignCenter);
  retry_layout->addStretch();
  retry_layout->addWidget(not_ready_);
  retry_layout->addWidget(retry_, 0, Qt::AlignCenter);
  retry_layout->addStretch();
  tabs_->setDocumentMode(true);
  tabs_->setTabsClosable(true);
  tabs_->setMovable(true);
  center_->addWidget(tabs_);
  center_->addWidget(retry_page);

  // Right: the inspector, what is chosen.
  auto* inspector = new QWidget;
  inspector->setObjectName("Inspector");
  auto* inspector_layout = new QVBoxLayout(inspector);
  inspector_layout->setContentsMargins(12, 10, 12, 8);
  inspector_layout->addWidget(Title("INSPECTOR"));
  inspector_layout->addWidget(properties_);
  inspector->setMinimumWidth(180);
  side->setMinimumWidth(160);

  auto* panes = new qtui::Splitter(Qt::Horizontal);
  panes->addWidget(side);
  panes->addWidget(center_);
  panes->addWidget(inspector);
  panes->setStretchFactor(1, 1);
  panes->setSizes({240, 720, 300});
  auto* whole = new QWidget;
  auto* whole_layout = new QHBoxLayout(whole);
  whole_layout->setContentsMargins(0, 0, 0, 0);
  whole_layout->setSpacing(0);
  whole_layout->addWidget(rail);
  whole_layout->addWidget(panes, 1);
  setCentralWidget(whole);
  palette_ = new CommandPalette(this);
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
  connect(properties_, &PropertyForm::Changed, this,
          [this](const std::string& property,
                 const std::optional<std::string>& value) {
            document().SetProperty(property, value);
          });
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
  file->addSeparator();
  file->addAction(actions_[Command::kImport]);
  file->addAction(actions_[Command::kExport]);
  file->addSeparator();
  file->addAction(actions_[Command::kCloseTab]);
  file->addAction(actions_[Command::kQuit]);
  QMenu* edit = menus_->addMenu("&Edit");
  for (Command c : {Command::kUndo, Command::kRedo, Command::kDelete}) {
    edit->addAction(actions_[c]);
  }
  QMenu* pipeline = menus_->addMenu("&Pipeline");
  for (Command c : {Command::kValidate, Command::kRun, Command::kStop}) {
    pipeline->addAction(actions_[c]);
  }
  QMenu* custom = menus_->addMenu("E&lements");
  for (Command c : {Command::kNewElement, Command::kBuildElement}) {
    custom->addAction(actions_[c]);
  }
  QMenu* view = menus_->addMenu("&View");
  palette_action_ = view->addAction("Command &Palette…");
  palette_action_->setShortcut(QKeySequence("Ctrl+K"));
  connect(palette_action_, &QAction::triggered, this,
          [this] { OpenPalette(); });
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
  // Delete on the canvas is the canvas's own key.
  actions_[Command::kDelete]->setShortcutContext(Qt::WidgetShortcut);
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
    case Command::kImport:
      Import();
      break;
    case Command::kCloseTab:
      Close(&document());
      break;
    case Command::kNewElement:
      custom_.New();
      break;
    case Command::kBuildElement:
      custom_.Build();
      break;
    case Command::kQuit:
      close();
      break;
    default:
      document().Do(command);
      break;
  }
  Refresh();
}

void Window::Refresh() {
  if (!refresh_timer_.isActive()) refresh_timer_.start(0);
}

void Window::RefreshNow() {
  Document& d = document();
  commands::State s;
  s.engine_ready = ready_.ready;
  s.building = custom_.building();
  d.Fill(s);  // busy: its own work; the window's is on the catalog
  for (const auto& [command, a] : actions_) {
    const std::string why = commands::WhyOff(command, s);
    a->setEnabled(why.empty());
    a->setToolTip(why.empty() ? a->text().remove('&') : Q(why));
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

  for (int i = 0; i < tabs_->count(); ++i) {
    const auto* tab = static_cast<Document*>(tabs_->widget(i));
    tabs_->setTabText(i,
                      Q(tab->name() + (tab->session().modified() ? " ●" : "")));
    tabs_->setTabToolTip(i, Q(tab->session().path()));
  }
  setWindowTitle(
      Q(d.name() + (d.session().modified() ? " ●" : "") + " — GstPipeStudio"));
  const bool exporting = d.exporting();
  status_->setText(Q(s.running             ? "Running…"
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
                          backups_ ? &*backups_ : nullptr});
  connect(d, &Document::StateChanged, this, [this] { Refresh(); });
  connect(d, &Document::Said, this,
          [this](const std::string& text) { Say(text); });
  connect(d, &Document::FileChanged, this, [this] { ListElements(); });
  connect(d, &Document::TemplatesChanged, this, [this] {
    ListElements();
    for (int i = 0; i < tabs_->count(); ++i) {
      static_cast<Document*>(tabs_->widget(i))->ReadTemplates();
    }
  });
  connect(d, &Document::OpenWanted, this,
          [this](const std::string& path) { Open(path); });
  connect(d, &Document::RunEnded, this,
          [this] { statusBar()->clearMessage(); });  // "Stopping…"
  const int index = tabs_->addTab(d, Q(d->name()));
  auto* close = new QToolButton;  // the scheme's, not the style's icon
  close->setObjectName("TabClose");
  close->setText("×");
  close->setToolTip("Close");
  connect(close, &QToolButton::clicked, this,
          [this, d] { emit tabs_->tabCloseRequested(tabs_->indexOf(d)); });
  tabs_->tabBar()->setTabButton(index, QTabBar::RightSide, close);
  tabs_->setCurrentIndex(index);
  return d;
}

Document& Window::Target() {
  if (tabs_->count() > 0 && document().untouched() && document().idle()) {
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
  tabs_->removeTab(tabs_->indexOf(document));
  delete document;
  if (tabs_->count() == 0) AddDocument()->Opened();  // never none
  Refresh();
}

void Window::Current(int index) {
  if (index < 0) return;  // the last one went; another comes
  for (int i = 0; i < tabs_->count(); ++i) {
    static_cast<Document*>(tabs_->widget(i))->SetCurrent(i == index);
  }
  ListElements();  // the templates beside its file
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
