// window.cc – see window.h.
// SPDX-License-Identifier: MIT
#include "ui/window/window.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMenu>
#include <QObject>
#include <QPoint>
#include <QPushButton>
#include <QScreen>
#include <QSize>
#include <QStackedWidget>
#include <QString>
#include <QTabWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QWidget>
#include <Qt>

#include "ai/audit/audit.h"
#include "ai/handoff/handoff.h"
#include "commands/commands.h"
#include "doc/backups/backups.h"
#include "doc/environment/environment.h"
#include "doc/library/library.h"
#include "doc/panechoice/panechoice.h"
#include "doc/session/session.h"
#include "doc/standing/standing.h"
#include "doc/support/support.h"
#include "engine/api/api.h"
#include "forge/store/store.h"
#include "forge/trial/trial.h"
#include "forge/workshop/workshop.h"
#include "model/catalog/catalog.h"
#include "model/padkey/padkey.h"
#include "os/files/files.h"
#include "os/toolchain/toolchain.h"
#include "qtui/frame.h"
#include "qtui/icons.h"
#include "qtui/prompt.h"
#include "qtui/scale.h"
#include "qtui/splitter.h"
#include "qtui/theme.h"
#include "ui/activity/activity.h"
#include "ui/aiguest/aiguest.h"
#include "ui/askflow/askflow.h"
#include "ui/canvas/canvas.h"
#include "ui/dock/dock.h"
#include "ui/document/document.h"
#include "ui/drawing/drawing.h"
#include "ui/elementflow/elementflow.h"
#include "ui/elementlist/elementlist.h"
#include "ui/elementstudio/elementstudio.h"
#include "ui/explorer/explorer.h"
#include "ui/fileflow/fileflow.h"
#include "ui/finder/finder.h"
#include "ui/help/help.h"
#include "ui/history/history.h"
#include "ui/inspector/inspector.h"
#include "ui/menus/menus.h"
#include "ui/panes/logpane.h"
#include "ui/panes/problemspane.h"
#include "ui/settings/settings.h"
#include "ui/sidebar/sidebar.h"
#include "ui/tabs/tabs.h"
#include "ui/templateflow/templateflow.h"
#include "ui/topbar/topbar.h"

namespace gps::ui {
namespace {

using commands::Command;

constexpr int kSideWidth = 248;
constexpr int kCenterWidth = 480;       // a pipeline's tab, at least
constexpr int kAiName = 40;             // letters of a client's name
constexpr std::size_t kRecent = 8;      // files of File > Open Recent
constexpr std::size_t kActivity = 200;  // things AI clients did, listed

QString Q(const std::string& text) { return QString::fromStdString(text); }

// What is being typed counts, though Enter was not pressed: a shortcut or a
// button of the top bar does not take the keyboard from it.
void FinishTyping() {
  auto* line = qobject_cast<QLineEdit*>(QApplication::focusWidget());
  if (line != nullptr && line->isModified()) emit line->editingFinished();
}

}  // namespace

Window::Window(engine::Engine& engine, Folders folders,
               std::function<doc::Readiness()> check, qtui::Prompt* prompt)
    : library_(engine),
      folders_(std::move(folders)),
      check_(std::move(check)),
      own_prompt_(prompt ? nullptr : new qtui::DialogPrompt(this)),
      prompt_(prompt ? prompt : own_prompt_.get()),
      menus_(new Menus(this)),
      tabs_(new Tabs),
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
      activity_(new ActivityPane([folder = folders_.ai_activity] {
        return ai::AuditLog(folder).Last(kActivity);
      })),
      side_(new SideBar),
      top_(new TopBar(menus_->bar(),
                      {action(Command::kUndo), action(Command::kRedo),
                       action(Command::kPalette), action(Command::kValidate),
                       action(Command::kStop), action(Command::kRun)})),
      center_(new QStackedWidget),
      not_ready_(new QLabel),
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
           .installed = [this] { ReadEverything(); },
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
               }}),
      ask_(*prompt_,
           {folders_.clients.places, folders_.clients.program, folders_.ai_app},
           {.let = [this] { return menus_->AiAction()->isChecked(); },
            .let_them = [this] { menus_->AiAction()->trigger(); },
            .settings = [this] { OpenSettings(); },
            .say = [this](const std::string& text) { Say(text); }}),
      finder_(new Finder(
          this, library_, background_,
          {.document = [this]() -> Document& { return document(); },
           .can_edit = [this] { return CanEdit(); },
           .busy = [this](int change) { Busy(change); },
           .say = [this](const std::string& text) { Say(text); },
           .own = [this] { return custom_.Editable(); },
           .edit = [this](const std::string& id) { OpenStudio(id); }})) {
  help_ =
      new Help(folders_.help,
               {.pipeline = [this](doc::SupportInfo& info) { Describe(info); },
                .lacking =
                    [this] {
                      return doc::Lacking(finder_->Factories(),
                                          os::CanBuild({"gstreamer-1.0"}));
                    },
                .gstreamer = [this] { return ready_.text; }},
               *menus_->bar(), this);
  connect(help_, &Help::ExampleWanted, this,
          [this](const std::string& path) { Target().files().OpenCopy(path); });
  auto* templates = new TemplateFlow(
      this, *prompt_, {folders_.template_libraries, folders_.trash},
      {.folder =
           [this] {
             const std::string& path = document().session().path();
             return path.empty() ? "" : os::FolderOf(path);
           },
       .open = [this](const std::string& path) { Open(path); },
       .say = [this](const std::string& text) { Say(text); },
       .changed = [this] { ReadTemplates(); }});
  connect(&finder_->list(), &ElementList::TemplateMenuWanted, templates,
          &TemplateFlow::ShowMenu);
  Lay();
  Connect();
  refresh_timer_.setSingleShot(true);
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
                              ReadEverything();
                            }});
    connect(guest_.get(), &AiGuest::Did, this,
            [this](const std::string& who, const std::string& what) {
              ShowAi(who, what);
            });
  }
  menus_->AiAction()->setVisible(guest_ != nullptr);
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
  ready_ = {false, ""};
  asking_ready_ = true;
  auto answer = std::make_shared<doc::Readiness>();
  Busy(+1);
  background_.Run([this, answer] { *answer = check_(); },
                  [this, answer] {
                    asking_ready_ = false;
                    Busy(-1);
                    ready_ = *answer;
                    not_ready_->setText(Q(ready_.text));
                    center_->setCurrentIndex(ready_.ready ? 0 : 1);
                    if (!ready_.ready) return;
                    library_.Refresh();  // what was asked before it was ready
                    ReadElements();
                    for (Document* d : Documents()) d->Opened();
                  });
}

void Window::ShowRecent(const std::vector<std::string>& paths) {
  recent_ = paths;
  menus_->ShowRecent(recent_);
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
    for (const Document* d : Documents()) d->dock().ShowGuest("", "");
  }
  menus_->AiAction()->setChecked(on && !why);
}

void Window::ShowAi(const std::string& who, const std::string& what) {
  const QString name = Q(who).left(kAiName);
  for (const Document* d : Documents()) {
    const bool here = d == document_;
    d->dock().ShowGuest(here ? name : "", here ? Q(what) : "");
  }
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

std::vector<ElementStudio*> Window::Studios() const {
  return tabs_->All<ElementStudio>();
}

ElementStudio* Window::studio() const {
  return qobject_cast<ElementStudio*>(tabs_->currentWidget());
}

Dock& Window::dock() const {
  const ElementStudio* element = studio();
  return element != nullptr ? element->dock() : document().dock();
}

void Window::closeEvent(QCloseEvent* event) {
  // What a run writes is finished first: the window closes when it has ended.
  // Closed again meanwhile, the run is cut off.
  for (Document* d : Documents()) {
    if (!d->running()) continue;
    connect(d, &Document::RunEnded, this, &QWidget::close,
            static_cast<Qt::ConnectionType>(Qt::QueuedConnection |
                                            Qt::UniqueConnection));
    d->Do(Command::kStop);
    event->ignore();
  }
  if (!event->isAccepted()) return;
  for (ElementStudio* studio : Studios()) {
    if (studio->unwritten()) tabs_->setCurrentWidget(studio);
    if (!studio->AskLeave()) {
      event->ignore();
      return;
    }
  }
  for (Document* d : Documents()) {
    if (backups_ && d->KeepBackup()) continue;  // asks nothing
    tabs_->setCurrentWidget(d);                 // the one asked about is shown
    if (!d->AskDiscard()) {
      event->ignore();
      return;
    }
  }
  for (Document* d : Documents()) d->End();
  event->accept();
}

// ---- how large it is all drawn

void Window::SetScale(int percent) {
  const int before = qtui::Scale();
  const QSizeF screen_now = QSizeF(screen()->availableSize()) * before;
  int to = qtui::ScaleFrom(percent, 0);
  const QSizeF least = minimumSize();
  while (to > 100 && (least.width() * to > screen_now.width() ||
                      least.height() * to > screen_now.height())) {
    to = qtui::ScaleFrom(to, -1);
  }
  if (to == before) return;
  qtui::SetScale(to);
  if (!isVisible()) {  // it was to be shown in its first size
    resize(size().boundedTo(screen()->availableSize()));
  }
  resize(size().expandedTo(minimumSize()));
  emit ScaleChanged(to);
}

bool Window::eventFilter(QObject* watched, QEvent* event) {
  if (event->type() != QEvent::Wheel || !watched->isWidgetType()) return false;
  const auto* wheel = static_cast<QWheelEvent*>(event);
  if (!(wheel->modifiers() & Qt::ControlModifier)) return false;
  for (const QObject* o = watched; o; o = o->parent()) {
    if (qobject_cast<const CanvasView*>(o)) return false;  // it has a zoom
  }
  constexpr int kNotch = 120;
  turned_ += wheel->angleDelta().y();
  if (const int steps = turned_ / kNotch; steps != 0) {
    turned_ -= steps * kNotch;
    SetScale(qtui::ScaleFrom(qtui::Scale(), steps));
    Say("Size of everything: " + std::to_string(qtui::Scale()) + "%");
  }
  return true;
}

// ---- the parts and what they say

void Window::Lay() {
  resize(1280, 800);
  setMinimumSize(760, 480);  // the top bar's buttons always fit
  qtui::Frameless(this);
  setMenuWidget(top_);

  side_->Add(qtui::Icon::kElements, "Elements", "Elements and templates",
             &finder_->list());
  side_->Add(qtui::Icon::kFolder, "Project", "The pipelines of a folder",
             explorer_);
  side_->Add(qtui::Icon::kHistory, "History",
             "Earlier versions of this pipeline", history_);
  side_->Add(qtui::Icon::kAi, "AI Activity", "What AI helpers did", activity_);
  if (QMenu* help = menus_->Named("Help")) {
    const QToolButton* button = side_->AddBelow(qtui::Icon::kHelp, "Help");
    connect(button, &QToolButton::clicked, this, [button, help] {
      const QPoint corner = button->mapToGlobal(QPoint(button->width(), 0));
      help->popup(corner);
    });
  }
  const QToolButton* settings =
      side_->AddBelow(qtui::Icon::kSettings, "Settings");
  connect(settings, &QToolButton::clicked, this,
          [this] { Do(Command::kSettings); });

  // The middle: the tabs, or why GStreamer is not ready.
  auto* retry = new QPushButton("Look Again");
  auto* retry_page = new QWidget;
  auto* retry_layout = new QVBoxLayout(retry_page);
  retry_layout->setSpacing(14);
  not_ready_->setWordWrap(true);
  not_ready_->setAlignment(Qt::AlignCenter);
  retry_layout->addStretch();
  retry_layout->addWidget(not_ready_);
  retry_layout->addWidget(retry, 0, Qt::AlignCenter);
  retry_layout->addStretch();
  connect(retry, &QPushButton::clicked, this, [this] { Start(); });
  center_->setObjectName("Center");
  center_->addWidget(tabs_);
  center_->addWidget(retry_page);

  auto* panes = new qtui::Splitter(Qt::Horizontal);
  panes->addWidget(side_);
  panes->addWidget(center_);
  panes->setStretchFactor(1, 1);
  panes->setCollapsible(0, false);
  panes->setSizes({kSideWidth, width() - kSideWidth});
  auto* whole = new QWidget;
  auto* whole_layout = new QHBoxLayout(whole);
  whole_layout->setContentsMargins(0, 0, 0, 0);
  whole_layout->setSpacing(0);
  whole_layout->addWidget(side_->rail());
  whole_layout->addWidget(panes, 1);
  setCentralWidget(whole);
}

void Window::Connect() {
  qApp->installEventFilter(this);
  connect(&refresh_timer_, &QTimer::timeout, this, [this] { RefreshNow(); });
  connect(menus_, &Menus::Wanted, this, [this](Command c) { Do(c); });
  connect(menus_, &Menus::OpenWanted, this,
          [this](const std::string& path) { Open(path); });
  connect(menus_, &Menus::SchemeWanted, this, [this](qtui::Scheme scheme) {
    qtui::Apply(scheme);
    emit SchemeChosen(scheme);
  });
  connect(menus_, &Menus::AiWanted, this, [this](bool on) {
    LetAi(on);
    emit AiLet(on);
  });
  connect(top_, &TopBar::WordPressed, this, [this] {
    const bool runs = studio() == nullptr && document().running();
    emit dock().Pressed(runs ? doc::Pane::kLive : doc::Pane::kProblems);
  });
  connect(tabs_, &Tabs::NewWanted, this, [this] { Do(Command::kNew); });
  connect(tabs_, &QTabWidget::currentChanged, this,
          [this](int index) { Current(index); });
  connect(tabs_, &QTabWidget::tabCloseRequested, this, [this](int index) {
    tabs_->setCurrentIndex(index);
    Do(Command::kCloseTab);
  });
  connect(side_, &SideBar::Changed, this, [this] { ShowHistory(); });
  connect(explorer_, &Explorer::OpenWanted, this,
          [this](const std::string& path) { Open(path); });
  connect(explorer_, &Explorer::Said, this,
          [this](const std::string& text) { Say(text); });
  connect(history_, &HistoryPane::Wanted, this,
          [this](const std::string& version, const QString& when) {
            document().BackTo(version, when.toStdString());
          });
}

void Window::Do(Command command) {
  FinishTyping();
  RefreshNow();  // a key may come before the menus were refreshed
  if (!action(command)->isEnabled()) return;
  Say("");  // what was said was of what was done before
  ElementStudio* element = studio();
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
    case Command::kActivity:
      side_->Show(activity_);
      break;
    case Command::kSettings:
      OpenSettings();
      break;
    case Command::kAskAi:
      AskAi();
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
    case Command::kPalette:
      finder_->Ask(*menus_);
      break;
    case Command::kImport:
      Import();
      break;
    case Command::kNextTab:
      tabs_->Step(+1);
      break;
    case Command::kPreviousTab:
      tabs_->Step(-1);
      break;
    case Command::kCloseTab:
      element != nullptr ? Close(element) : Close(&document());
      break;
    case Command::kNewElement:
      custom_.New();
      break;
    case Command::kOpenElement:
      custom_.Open();
      break;
    case Command::kBuildElement:
      element != nullptr ? element->Build() : custom_.Build();
      break;
    case Command::kQuit:
      close();
      break;
    default:
      if (element == nullptr || command == Command::kStop) {
        document().Do(command);
      } else if (command == Command::kSave) {
        element->Write();
      } else if (command == Command::kUndo) {
        element->Undo();
      } else if (command == Command::kRedo) {
        element->Redo();
      } else if (command == Command::kTogglePane) {
        element->TogglePane();
      }
      break;
  }
  Refresh();
}

void Window::Refresh() {
  if (!refresh_timer_.isActive()) refresh_timer_.start(0);
}

commands::State Window::State() const {
  commands::State s;
  s.engine_ready = ready_.ready;
  s.building = custom_.building();
  document().Fill(s);  // busy: its own work; the window's is on the catalog
  if (const ElementStudio* element = studio()) {
    s.in_studio = true;
    s.can_undo = element->CanUndo();
    s.can_redo = element->CanRedo();
    s.empty = true;  // of a pipeline there is nothing to say
  }
  return s;
}

bool Window::CanEdit() const {
  commands::State editing = State();
  editing.has_selection = true;
  return commands::WhyOff(Command::kDelete, editing).empty();
}

void Window::RefreshNow() {
  Document& d = document();
  Remember(d.session().path());
  explorer_->Follow(d.session().path());
  const commands::State s = State();
  for (ElementStudio* each : Studios()) each->SetBuilding(s.building);
  menus_->Refresh(s);
  const bool can_edit = CanEdit();
  Let(d.canvas(), can_edit || s.validating || s.running);
  d.canvas().Flow(s.running);
  Let(finder_->list(), can_edit && ready_.ready);
  d.inspector().SetCanEdit(can_edit);

  for (Document* tab : Documents()) {
    const std::string& path = tab->session().path();
    tabs_->Tell(tab, Q(tab->name()), tab->session().modified(),
                Q(path.empty() ? "In no file yet" : path));
  }
  for (ElementStudio* tab : Studios()) {
    tabs_->Tell(tab, Q(tab->name()), tab->unwritten(),
                Q("Your element " + tab->id()));
  }
  setWindowTitle(tabs_->tabText(tabs_->currentIndex()).replace("&&", "&") +
                 " — GstPipeStudio");
  ShowStanding();
}

void Window::Let(QWidget& part, bool on) {
  if (part.isEnabled() == on) return;
  QWidget* before = QApplication::focusWidget();
  part.setEnabled(on);
  if (!on && before != nullptr &&
      (before == &part || part.isAncestorOf(before))) {
    had_keyboard_ = before;
    got_keyboard_ = QApplication::focusWidget();  // Qt gave it to the next
  } else if (on && had_keyboard_ != nullptr &&
             (had_keyboard_ == &part || part.isAncestorOf(had_keyboard_))) {
    if (before == got_keyboard_) had_keyboard_->setFocus();
    had_keyboard_ = nullptr;
  }
}

void Window::ShowStanding() {
  const commands::State s = State();
  if (const ElementStudio* element = studio()) {
    top_->ShowStanding(element->Standing(), false);
    return;
  }
  const doc::Standing standing =
      document().StandingFor(s, asking_ready_ ? "Looking for GStreamer"
                                : s.building  ? "Building your element"
                                              : "");
  top_->ShowStanding(standing, s.running);
  document().dock().ShowStanding(standing);
}

// ---- the tabs

Document* Window::AddDocument() {
  auto* d = new Document({library_, folders_.template_libraries, *prompt_,
                          folders_.packaging, [this] { return ready_.ready; },
                          backups_ ? &*backups_ : nullptr, folders_.known,
                          folders_.projects, [this] { return finder_->own(); },
                          folders_.home});
  int number = 1;  // the first no other unnamed one has
  const std::vector<Document*> open = Documents();
  while (std::ranges::any_of(open, [number](const Document* each) {
    return each->session().path().empty() && each->Number() == number;
  })) {
    ++number;
  }
  d->set_number(number);
  connect(d, &Document::OwnWanted, this, [this] { Do(Command::kNewElement); });
  connect(d, &Document::FileWanted, this, [this] { Do(Command::kOpen); });
  connect(d, &Document::AskWanted, this, [this] { Do(Command::kAskAi); });
  connect(d, &Document::Pasted, this,
          [this](const std::string& text) { Import(text); });
  connect(d, &Document::StateChanged, this, [this] { Refresh(); });
  connect(d, &Document::Ticked, this, [this, d] {
    if (d == document_) ShowStanding();
  });
  connect(d, &Document::Said, this,
          [d](const std::string& text) { d->dock().Say(Q(text)); });
  connect(d, &Document::CancelWanted, this, [this, d] {
    d->Cancel();
    custom_.Cancel();
  });
  connect(d, &Document::FileChanged, this, [this] {
    ReadElements();
    ShowHistory();  // a save went over what was there
  });
  connect(d, &Document::TemplatesChanged, this, [this] { ReadTemplates(); });
  connect(d, &Document::OpenWanted, this,
          [this](const std::string& path) { Open(path); });
  connect(d, &Document::FollowWanted, finder_, &Finder::AskAfter);
  connect(d, &Document::MenuWanted, this,
          [this](const QPoint& at) { ShowMenu(at); });
  tabs_->Add(d, Q(d->name()));
  return d;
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
  connect(studio, &ElementStudio::CancelWanted, this,
          [this] { custom_.Cancel(); });
  connect(studio, &ElementStudio::UseWanted, this,
          [this, studio] { Use(studio->id()); });
  tabs_->Add(studio, Q(studio->name()));
}

void Window::Close(ElementStudio* studio) {
  if (!studio->AskLeave()) return;
  tabs_->removeTab(tabs_->indexOf(studio));
  studio->deleteLater();  // it may be its own button that asked
  Refresh();
}

Document& Window::Target() {
  if (document_ != nullptr && document().untouched() && document().idle()) {
    tabs_->setCurrentWidget(document_);
    return document();
  }
  return *AddDocument();
}

void Window::Import(const std::optional<std::string>& pasted) {
  const bool fresh = !(document().untouched() && document().idle());
  Document& d = Target();
  const bool begun =
      pasted ? d.files().ImportText(*pasted) : d.files().Import();
  if (!fresh) return;
  // The tab made for it goes when nothing comes.
  if (!begun) {
    Close(&d);
  } else if (!d.idle()) {
    connect(
        &d, &Document::NothingCame, this, [this, &d] { Close(&d); },
        static_cast<Qt::ConnectionType>(Qt::QueuedConnection |
                                        Qt::SingleShotConnection));
  }
}

void Window::Close(Document* document) {
  if (!document->AskDiscard()) return;
  document->DropBackup();
  document->End();
  if (Documents().size() == 1) {  // never none
    document->set_number(0);      // its name is free: "Untitled" again
    AddDocument()->Opened();
  }
  tabs_->removeTab(tabs_->indexOf(document));
  if (document_ == document) {  // an element's tab is in front now
    document_ = Documents().front();
  }
  delete document;
  Refresh();
}

void Window::Current(int index) {
  if (index < 0) return;  // the last one went; another comes
  const bool pipeline = studio() == nullptr;
  if (pipeline) {
    document_ = qobject_cast<Document*>(tabs_->widget(index));
    ReadElements();  // the templates beside its file
    ShowHistory();
  }
  // An element's tab behind a pipeline's asks for no room.
  center_->setMinimumWidth(pipeline ? kCenterWidth : 0);
  side_->SetOff(!pipeline);
  Refresh();
}

void Window::ReadElements() { finder_->Read(ready_.ready); }

void Window::ReadEverything() {
  ReadElements();
  for (Document* d : Documents()) d->ReadCatalog();
}

void Window::ReadTemplates() {
  ReadElements();
  for (Document* d : Documents()) d->ReadTemplates();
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

void Window::ShowMenu(const QPoint& at) {
  RefreshNow();  // what can be done with the selection
  auto* menu = new QMenu(this);
  menu->setAttribute(Qt::WA_DeleteOnClose);
  menu->setToolTipsVisible(true);
  const auto add = [&](std::initializer_list<Command> commands) {
    for (const Command c : commands) menu->addAction(action(c));
    menu->addSeparator();
  };
  const Selection selection = document().canvas().selection();
  const bool can_edit = CanEdit();
  if (const auto* key = std::get_if<model::SrcPadKey>(&selection)) {
    QAction* between = menu->addAction("Put an Element in Between…");
    between->setEnabled(can_edit);
    connect(between, &QAction::triggered, this, [this, link = *key] {
      finder_->AskAfter(link.element, model::PadText(link));
    });
    add({Command::kDelete});
  } else if (!BoxesIn(selection).empty()) {
    add({Command::kCut, Command::kCopy, Command::kDuplicate, Command::kDelete});
  }
  QAction* element = menu->addAction("Add an Element…");
  element->setEnabled(can_edit);
  connect(element, &QAction::triggered, this,
          [this] { finder_->AskElement(); });
  add({Command::kPaste, Command::kSelectAll});
  add({Command::kUndo, Command::kRedo});
  add({Command::kFit, Command::kArrange, Command::kValidate, Command::kRun});
  menu->popup(at);
}

void Window::AskAi() {
  std::vector<ai::Trouble> troubles;
  for (const ProblemsPane::Entry& entry : document().problems().shown()) {
    if (entry.is_error) troubles.push_back({entry.where, entry.text});
  }
  ask_.Ask(troubles);
}

void Window::OpenSettings() {
  const QAction* ai = menus_->AiAction();
  SettingsDialog::Clients clients = folders_.clients;
  if (!folders_.ai_activity.empty()) {
    clients.came = [folder = folders_.ai_activity] {
      return ai::AuditLog(folder).LastVisit();
    };
  }
  auto* dialog = new SettingsDialog(menus_->ShownScheme(), qtui::Scale(),
                                    ai->isChecked(), std::move(clients), this);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  // The menu's own actions: one way in, whichever the user takes.
  connect(dialog, &SettingsDialog::SchemeChosen, this,
          [this](qtui::Scheme s) { menus_->SchemeAction(s)->trigger(); });
  connect(dialog, &SettingsDialog::ScaleChosen, this, [this, dialog](int to) {
    SetScale(to);
    dialog->ShowScale(qtui::Scale());  // it may not fit
  });
  connect(this, &Window::ScaleChanged, dialog, &SettingsDialog::ShowScale);
  connect(dialog, &SettingsDialog::AiLet, this, [this](bool on) {
    QAction* let = menus_->AiAction();
    if (let->isChecked() != on) let->trigger();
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
    info.nvidia_elements = static_cast<int>(std::ranges::count_if(
        finder_->Factories(), &model::FactoryEntry::nvidia));
  }
}

void Window::Busy(int change) {
  busy_ += change;
  Refresh();
}

void Window::Say(const std::string& text) { dock().Say(Q(text)); }

}  // namespace gps::ui
