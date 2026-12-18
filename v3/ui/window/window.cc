// window.cc – see window.h.
// SPDX-License-Identifier: MIT
#include "ui/window/window.h"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <QAction>
#include <QCloseEvent>
#include <QKeySequence>
#include <QLabel>
#include <QList>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QPushButton>
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QString>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QWidget>
#include <Qt>

#include "commands/commands.h"
#include "doc/editrules/editrules.h"
#include "doc/environment/environment.h"
#include "doc/library/library.h"
#include "doc/session/session.h"
#include "doc/templates/templates.h"
#include "engine/api/api.h"
#include "model/catalog/catalog.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"
#include "qtui/prompt.h"
#include "ui/canvas/canvas.h"
#include "ui/docview/docview.h"
#include "ui/drawer/elementlist.h"
#include "ui/drawer/propertyform.h"
#include "ui/fileflow/fileflow.h"
#include "ui/panes/logpane.h"
#include "ui/panes/metricspane.h"
#include "ui/panes/validationpane.h"
#include "ui/runflow/runflow.h"

namespace gps::ui {
namespace {

using commands::Command;

constexpr int kSayMs = 6000;

QString Q(const std::string& text) { return QString::fromStdString(text); }

doc::Why Problem(std::variant<doc::Editor::Added, std::string> added) {
  if (auto* why = std::get_if<std::string>(&added)) return *why;
  return std::nullopt;
}

}  // namespace

Window::Window(engine::Engine& engine, Folders folders,
               std::function<doc::Readiness()> check, qtui::Prompt* prompt)
    : library_(engine),
      session_(library_, std::move(folders.template_libraries)),
      check_(std::move(check)),
      own_prompt_(prompt ? nullptr : new qtui::DialogPrompt(this)),
      prompt_(prompt ? prompt : own_prompt_.get()),
      canvas_(new CanvasView),
      elements_(new ElementList),
      properties_(new PropertyForm),
      validation_(new ValidationPane),
      log_(new LogPane),
      metrics_(new MetricsPane),
      panes_(new QTabWidget),
      center_(new QStackedWidget),
      not_ready_(new QLabel),
      status_(new QLabel),
      cancel_(new QPushButton("Cancel")),
      retry_(new QPushButton("Retry")),
      files_(session_, library_, *prompt_, background_,
             {.opened = [this] { Opened(); },
              .saved =
                  [this] {
                    ListElements();  // the templates beside it
                    Refresh();
                  },
              .busy = [this](int change) { Busy(change); },
              .say = [this](const std::string& text) { Say(text); }}),
      runs_(
          session_, library_, background_,
          {*panes_, *validation_, *log_, *metrics_, *canvas_},
          [this] { return ready_.ready; }, [this] { return busy_ > 0; }),
      exports_(session_, library_, *prompt_, background_, *panes_, *log_,
               std::move(folders.packaging),
               {.busy = [this](int change) { Busy(change); },
                .say = [this](const std::string& text) { Say(text); }}) {
  Lay();
  BuildMenus();
  Connect();
  refresh_timer_.setSingleShot(true);
  connect(&refresh_timer_, &QTimer::timeout, this, [this] { RefreshNow(); });
  ShowDocument();
  RefreshNow();
}

Window::~Window() { exports_.Cancel(); }  // not waited for long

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
                    Opened();
                  });
}

void Window::Open(const std::string& path) { files_.Open(path); }

bool Window::idle() const {
  return busy_ == 0 && runs_.idle() && !refresh_timer_.isActive();
}

QAction* Window::action(Command command) const { return actions_.at(command); }

void Window::closeEvent(QCloseEvent* event) {
  if (!files_.AskDiscard()) {
    event->ignore();
    return;
  }
  exports_.Cancel();
  runs_.EndNow();
  event->accept();
}

// ---- the panels and what they say

void Window::Lay() {
  resize(1280, 800);
  auto* drawer = new QSplitter(Qt::Vertical);
  drawer->addWidget(elements_);
  drawer->addWidget(properties_);
  auto* retry_page = new QWidget;
  auto* retry_layout = new QVBoxLayout(retry_page);
  not_ready_->setWordWrap(true);
  not_ready_->setAlignment(Qt::AlignCenter);
  retry_layout->addStretch();
  retry_layout->addWidget(not_ready_);
  retry_layout->addWidget(retry_, 0, Qt::AlignCenter);
  retry_layout->addStretch();
  center_->addWidget(canvas_);
  center_->addWidget(retry_page);
  panes_->addTab(validation_, "Validation");
  panes_->addTab(log_, "Log");
  panes_->addTab(metrics_, "Metrics");
  auto* middle = new QSplitter(Qt::Vertical);
  middle->addWidget(center_);
  middle->addWidget(panes_);
  middle->setStretchFactor(0, 3);
  middle->setStretchFactor(1, 1);
  auto* whole = new QSplitter(Qt::Horizontal);
  whole->addWidget(drawer);
  whole->addWidget(middle);
  whole->setStretchFactor(1, 1);
  whole->setSizes({300, 980});
  setCentralWidget(whole);
  statusBar()->addPermanentWidget(status_);
  statusBar()->addPermanentWidget(cancel_);
}

void Window::Connect() {
  connect(retry_, &QPushButton::clicked, this, [this] { Start(); });
  connect(cancel_, &QPushButton::clicked, this, [this] {
    runs_.Cancel();
    exports_.Cancel();
  });
  connect(&runs_, &RunFlow::Changed, this, [this] { Refresh(); });
  connect(&runs_, &RunFlow::RunEnded, this,
          [this] { statusBar()->clearMessage(); });  // "Stopping…"
  connect(canvas_, &CanvasView::Selected, this, [this](const Selection& s) {
    ShowSelected(*properties_, session_, library_, s);
    Refresh();
  });
  connect(canvas_, &CanvasView::LinkWanted, this,
          [this](const std::string& src, const std::string& src_pad,
                 const std::string& sink, const std::string& sink_pad) {
            Edit([&](doc::Editor& e) {
              return e.Connect({src, src_pad, sink, sink_pad}, "");
            });
          });
  connect(canvas_, &CanvasView::DeleteWanted, this,
          [this] { Do(Command::kDelete); });
  connect(elements_, &ElementList::FactoryAdded, this,
          [this](const std::string& factory) {
            WithFactories({factory}, [this, factory] {
              Edit([&](doc::Editor& e) { return Problem(e.Add(factory, {})); });
            });
          });
  connect(elements_, &ElementList::TemplateAdded, this,
          [this](const std::string& name) {
            const auto content = session_.templates()(name);
            const auto* g = std::get_if<model::Graph>(&content);
            WithFactories(
                g ? FactoriesOf(session_, *g) : std::vector<std::string>{},
                [this, name] {
                  Edit([&](doc::Editor& e) {
                    return Problem(e.AddTemplate(name, {}));
                  });
                });
          });
  connect(properties_, &PropertyForm::Changed, this,
          [this](const std::string& property,
                 const std::optional<std::string>& value) {
            const auto* id = std::get_if<std::string>(&canvas_->selection());
            if (!id) return;
            Edit([&](doc::Editor& e) {
              return e.SetProperties(*id, {{property, value}});
            });
          });
  connect(properties_, &PropertyForm::CapsChanged, this,
          [this](const std::string& caps) {
            const auto* key =
                std::get_if<model::SrcPadKey>(&canvas_->selection());
            if (!key) return;
            Edit([&](doc::Editor& e) {
              return e.SetCaps(key->element, model::PadText(*key), caps);
            });
          });
  connect(properties_, &PropertyForm::SinkPadChanged, this,
          [this](const std::string& property,
                 const std::optional<std::string>& value) {
            const auto* key =
                std::get_if<model::SrcPadKey>(&canvas_->selection());
            if (!key) return;
            Edit([&](doc::Editor& e) {
              return e.SetSinkPadProperties(key->element, model::PadText(*key),
                                            {{property, value}});
            });
          });
  connect(validation_, &ValidationPane::ElementClicked, this,
          [this](const std::string& element) {
            const auto owners = session_.Owners();  // a template's member
            const auto owner = owners.find(element);
            canvas_->Select(owner == owners.end() ? element : owner->second);
            ShowSelected(*properties_, session_, library_,
                         canvas_->selection());
            Refresh();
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
  QMenu* file = menuBar()->addMenu("&File");
  for (Command c : {Command::kNew, Command::kOpen, Command::kSave,
                    Command::kSaveAs, Command::kSaveTemplate}) {
    file->addAction(actions_[c]);
  }
  file->addSeparator();
  file->addAction(actions_[Command::kImport]);
  file->addAction(actions_[Command::kExport]);
  file->addSeparator();
  file->addAction(actions_[Command::kQuit]);
  QMenu* edit = menuBar()->addMenu("&Edit");
  for (Command c : {Command::kUndo, Command::kRedo, Command::kDelete}) {
    edit->addAction(actions_[c]);
  }
  QMenu* pipeline = menuBar()->addMenu("&Pipeline");
  for (Command c : {Command::kValidate, Command::kRun, Command::kStop}) {
    pipeline->addAction(actions_[c]);
  }
  // Delete on the canvas is the canvas's own key.
  actions_[Command::kDelete]->setShortcutContext(Qt::WidgetShortcut);
}

void Window::Do(Command command) {
  RefreshNow();  // a key may come before the menus were refreshed
  if (!action(command)->isEnabled()) return;
  switch (command) {
    case Command::kNew:
      files_.New();
      break;
    case Command::kOpen:
      files_.OpenAsked();
      break;
    case Command::kSave:
      files_.Save();
      break;
    case Command::kSaveAs:
      files_.SaveAs();
      break;
    case Command::kSaveTemplate:
      files_.SaveTemplate();
      break;
    case Command::kImport:
      files_.Import();
      break;
    case Command::kExport:
      exports_.Export();
      break;
    case Command::kQuit:
      close();
      break;
    case Command::kUndo:
      session_.Undo();
      Changed();
      break;
    case Command::kRedo:
      session_.Redo();
      Changed();
      break;
    case Command::kDelete: {
      const Selection selection = canvas_->selection();
      if (const auto* id = std::get_if<std::string>(&selection)) {
        Edit([&](doc::Editor& e) { return e.Remove(*id, false); });
      } else if (const auto* key = std::get_if<model::SrcPadKey>(&selection)) {
        Edit([&](doc::Editor& e) {
          return e.Disconnect(key->element, model::PadText(*key));
        });
      }
      break;
    }
    case Command::kValidate:
      runs_.ValidateNow();
      break;
    case Command::kRun:
      if (const auto why = runs_.Run()) Say(*why);
      break;
    case Command::kStop:
      runs_.Stop();
      Say("Stopping…");
      break;
  }
  Refresh();
}

void Window::Refresh() {
  if (!refresh_timer_.isActive()) refresh_timer_.start(0);
}

void Window::RefreshNow() {
  const model::Graph& g = session_.graph();
  commands::State s;
  s.engine_ready = ready_.ready;
  s.empty = g.elements().empty() && g.templates().empty();
  s.can_undo = session_.CanUndo();
  s.can_redo = session_.CanRedo();
  s.has_selection =
      !std::holds_alternative<std::monostate>(canvas_->selection());
  s.validating = runs_.validating();
  s.running = runs_.running();
  s.busy = busy_ > 0;
  if (const auto& v = session_.validation()) {
    s.verdict = v->report.status != engine::Report::Status::kOk
                    ? commands::Verdict::kProblem
                : v->report.complete ? commands::Verdict::kReady
                                     : commands::Verdict::kIncomplete;
  }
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
  canvas_->setEnabled(can_edit || s.validating);
  elements_->setEnabled(can_edit && ready_.ready);
  properties_->setEnabled(can_edit);

  const std::string& path = session_.path();
  const std::string name =
      path.empty() ? "Untitled" : path.substr(path.rfind('/') + 1);
  setWindowTitle(
      Q(name + (session_.modified() ? " ●" : "") + " — GstPipeStudio"));
  const bool exporting = exports_.exporting();
  status_->setText(Q(s.running      ? "Running…"
                     : s.validating ? "Validating…"
                     : exporting    ? "Exporting…"
                     : busy_ > 0    ? "Working…"
                                    : ready_.text));
  cancel_->setVisible(s.validating || exporting);
}

// ---- the document

void Window::Edit(const Change& change) {
  const doc::Why why = session_.Edit([&](model::Graph& g) {
    doc::Editor editor(g, library_, session_.templates());
    return change(editor);
  });
  if (why) {
    Say(*why);
    Refresh();
    return;
  }
  Changed();
}

void Window::Changed() {
  ShowDocument();
  runs_.Edited();
}

void Window::ShowDocument() {
  runs_.Forget();  // a run's numbers are of the document it ran
  canvas_->Show(session_.graph(), PadsOf(session_, library_));
  ShowSelected(*properties_, session_, library_, canvas_->selection());
  Refresh();
}

void Window::WithFactories(const std::vector<std::string>& factories,
                           const std::function<void()>& then) {
  const std::vector<std::string> missing = library_.Missing(factories);
  if (missing.empty()) {
    then();
    return;
  }
  Busy(+1);
  background_.Run([this, missing] { library_.Prefetch(missing); },
                  [this, then] {
                    Busy(-1);
                    then();
                  });
}

void Window::ListElements() {
  std::vector<std::string> templates;
  for (const doc::TemplateFile& t : session_.TemplateFiles()) {
    templates.push_back(t.name);
  }
  if (!ready_.ready) {
    elements_->Show({}, templates);
    return;
  }
  auto factories = std::make_shared<std::vector<model::FactoryEntry>>();
  Busy(+1);
  background_.Run([this, factories] { *factories = library_.Factories(); },
                  [this, factories, templates] {
                    Busy(-1);
                    elements_->Show(*factories, templates);
                  });
}

void Window::Opened() {
  ListElements();  // the templates beside it
  validation_->ShowText("Not validated yet");
  WithFactories(FactoriesOf(session_, session_.graph()), [this] {
    ShowDocument();
    runs_.ValidateNow();
  });
}

void Window::Busy(int change) {
  busy_ += change;
  Refresh();
}

void Window::Say(const std::string& text) {
  statusBar()->showMessage(Q(text), kSayMs);
}

}  // namespace gps::ui
