// window.cc – see window.h.
// SPDX-License-Identifier: MIT
#include "ui/window/window.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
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
#include <QMetaObject>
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
#include "doc/importing/importing.h"
#include "doc/launchtext/launchtext.h"
#include "doc/library/library.h"
#include "doc/session/session.h"
#include "doc/templates/templates.h"
#include "doc/trend/trend.h"
#include "engine/api/api.h"
#include "model/catalog/catalog.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "os/clock/clock.h"
#include "qtui/prompt.h"
#include "ui/canvas/canvas.h"
#include "ui/drawer/elementlist.h"
#include "ui/drawer/propertyform.h"
#include "ui/panes/logpane.h"
#include "ui/panes/metricspane.h"
#include "ui/panes/validationpane.h"

namespace gps::ui {
namespace {

using commands::Command;

// As the MCP's add_gst_launch: played this long, pads that come later are
// found.
constexpr std::int64_t kImportProbeMs = 1000;
constexpr int kSayMs = 6000;

QString Q(const std::string& text) { return QString::fromStdString(text); }

bool Empty(const model::Graph& g) {
  return g.elements().empty() && g.templates().empty();
}

const model::Graph::Template* Reference(const model::Graph& g,
                                        const std::string& id) {
  for (const model::Graph::Template& t : g.templates()) {
    if (t.id == id && g.IsReference(t)) return &t;
  }
  return nullptr;
}

const model::Graph::Link* LinkOf(const model::Graph& g,
                                 const model::SrcPadKey& key) {
  for (const model::Graph::Link& l : g.links()) {
    if (l.src == key) return &l;
  }
  return nullptr;
}

// A reference's template, as its file has it; none when it is not found.
std::optional<model::Graph> ContentOf(const doc::Session& session,
                                      const model::Graph::Template& t) {
  const std::string* name = t.Get("template");
  if (!name) return std::nullopt;
  auto content = session.templates()(*name);
  if (auto* g = std::get_if<model::Graph>(&content)) return std::move(*g);
  return std::nullopt;
}

std::optional<model::FactoryInfo> InfoOf(doc::Library& library,
                                         const std::string& factory) {
  auto answer = library.Factory(factory);
  if (auto* info = std::get_if<model::FactoryInfo>(&answer)) {
    return std::move(*info);
  }
  return std::nullopt;
}

doc::Why Problem(std::variant<doc::Editor::Added, std::string> added) {
  if (auto* why = std::get_if<std::string>(&added)) return *why;
  return std::nullopt;
}

}  // namespace

// A run's lines and end come on the engine's thread; they are told to the
// window on its own. Posted events die with the window.
class Window::Observer : public engine::RunObserver {
 public:
  explicit Observer(Window* window) : window_(window) {}
  void Log(const std::string& line) override {
    QMetaObject::invokeMethod(
        window_, [w = window_, line] { w->log_->Append(line); },
        Qt::QueuedConnection);
  }
  void Sample(const engine::MetricsSample& sample) override {
    QMetaObject::invokeMethod(
        window_, [w = window_, sample] { w->Sampled(sample); },
        Qt::QueuedConnection);
  }
  void Finished(const engine::RunResult& result) override {
    QMetaObject::invokeMethod(
        window_, [w = window_, result] { w->RunFinished(result); },
        Qt::QueuedConnection);
  }

 private:
  Window* window_;
};

Window::Window(engine::Engine& engine,
               std::vector<std::string> template_libraries,
               std::function<doc::Readiness()> check, qtui::Prompt* prompt)
    : library_(engine),
      session_(library_, std::move(template_libraries)),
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
      cancel_(new QPushButton("Cancel")) {
  resize(1280, 800);
  auto* drawer = new QSplitter(Qt::Vertical);
  drawer->addWidget(elements_);
  drawer->addWidget(properties_);
  auto* retry_page = new QWidget;
  auto* retry_layout = new QVBoxLayout(retry_page);
  not_ready_->setWordWrap(true);
  not_ready_->setAlignment(Qt::AlignCenter);
  auto* retry = new QPushButton("Retry");
  retry_layout->addStretch();
  retry_layout->addWidget(not_ready_);
  retry_layout->addWidget(retry, 0, Qt::AlignCenter);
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
  BuildMenus();

  connect(retry, &QPushButton::clicked, this, [this] { Start(); });
  connect(cancel_, &QPushButton::clicked, this, [this] {
    schedule_.Cancel();
    Schedule();
  });
  connect(canvas_, &CanvasView::Selected, this, [this](const Selection& s) {
    ShowProperties(s);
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
            WithFactories(g ? FactoriesOf(*g) : std::vector<std::string>{},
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
            ShowProperties(canvas_->selection());
            Refresh();
          });

  validation_timer_.setSingleShot(true);
  connect(&validation_timer_, &QTimer::timeout, this, [this] { Validate(); });
  refresh_timer_.setSingleShot(true);
  connect(&refresh_timer_, &QTimer::timeout, this, [this] { RefreshNow(); });
  ShowDocument();
  RefreshNow();
}

Window::~Window() {
  run_.reset();  // stops the run and waits for it: its observer posts here
}

void Window::Start() {
  ready_ = {false, "Checking GStreamer…"};
  auto answer = std::make_shared<doc::Readiness>();
  Busy(+1);
  background_.Run([this, answer] { *answer = check_(); },
                  [this, answer] {
                    Busy(-1);
                    started_ = true;
                    ready_ = *answer;
                    not_ready_->setText(Q(ready_.text));
                    center_->setCurrentIndex(ready_.ready ? 0 : 1);
                    if (!ready_.ready) return;
                    library_.Refresh();  // what was asked before it was ready
                    ListElements();
                    Opened();
                  });
}

void Window::Open(const std::string& path) {
  if (!AskDiscard()) return;
  session_.New();  // what was there is let go: Open does not go over it
  if (auto why = session_.Open(path)) prompt_->ShowError(*why);
  ListElements();  // the templates beside it
  Opened();
}

bool Window::idle() const {
  return busy_ == 0 && !schedule_.running() &&
         !schedule_.DueIn(os::Now()).has_value() && !run_ &&
         !refresh_timer_.isActive();
}

QAction* Window::action(Command command) const { return actions_.at(command); }

void Window::closeEvent(QCloseEvent* event) {
  if (!AskDiscard()) {
    event->ignore();
    return;
  }
  run_.reset();
  event->accept();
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
      New();
      break;
    case Command::kOpen:
      OpenAsked();
      break;
    case Command::kSave:
      Save();
      break;
    case Command::kSaveAs:
      SaveAs();
      break;
    case Command::kSaveTemplate:
      SaveTemplate();
      break;
    case Command::kImport:
      Import();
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
      schedule_.DueNow();
      Schedule();
      break;
    case Command::kRun:
      Run();
      break;
    case Command::kStop:
      if (run_) run_->Stop();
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
  s.empty = Empty(g);
  s.can_undo = session_.CanUndo();
  s.can_redo = session_.CanRedo();
  s.has_selection =
      !std::holds_alternative<std::monostate>(canvas_->selection());
  s.validating = schedule_.running();
  s.running = run_.has_value();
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
  status_->setText(Q(s.running      ? "Running…"
                     : s.validating ? "Validating…"
                     : busy_ > 0    ? "Working…"
                                    : ready_.text));
  cancel_->setVisible(s.validating);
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
  schedule_.Edited(os::Now());
  Schedule();
}

void Window::ShowDocument() {
  if (!trend_.empty()) {  // a run's numbers are of the document it ran
    trend_.Clear();
    canvas_->ShowNotes({});
  }
  const model::Graph& g = session_.graph();
  Pads pads;
  for (const model::Graph::Element& e : g.elements()) {
    if (const auto info = InfoOf(library_, e.factory)) {
      pads[e.name] = info->pad_templates;
    }
  }
  for (const model::Graph::Template& t : g.templates()) {
    if (!g.IsReference(t)) continue;
    if (const auto content = ContentOf(session_, t)) {
      pads[t.id] = doc::OpenPads(*content, library_);
    }
  }
  canvas_->Show(g, pads);
  ShowProperties(canvas_->selection());
  Refresh();
}

void Window::ShowProperties(const Selection& selection) {
  const model::Graph& g = session_.graph();
  if (const auto* id = std::get_if<std::string>(&selection)) {
    if (const model::Graph::Element* e = g.Find(*id)) {
      if (const auto info = InfoOf(library_, e->factory)) {
        properties_->ShowElement(*id, *info, e->props);
        return;
      }
    }
    if (const model::Graph::Template* t = Reference(g, *id)) {
      std::vector<std::string> parameters;
      if (const auto content = ContentOf(session_, *t)) {
        for (const model::Graph::Expose& x : content->exposed()) {
          parameters.push_back(x.name);
        }
      }
      Values values;
      for (const auto& [key, value] : t->keys) {
        if (key.starts_with("prop.")) values[key.substr(5)] = value;
      }
      const std::string* name = t->Get("template");
      properties_->ShowTemplate(*id, name ? *name : "", parameters, values);
      return;
    }
  }
  if (const auto* key = std::get_if<model::SrcPadKey>(&selection)) {
    if (const model::Graph::Link* l = LinkOf(g, *key)) {
      std::vector<model::PropertyInfo> sink_pad;
      if (const model::Graph::Element* sink = g.Find(l->sink.element)) {
        if (const auto info = InfoOf(library_, sink->factory)) {
          for (const model::PadTemplateInfo& p : info->pad_templates) {
            if (!p.is_src && p.name == l->sink.name) {
              sink_pad = p.pad_properties;
            }
          }
        }
      }
      properties_->ShowLink(
          model::DisplayName(l->src) + " → " + model::DisplayName(l->sink),
          l->caps, sink_pad, l->sink_pad_props);
      return;
    }
  }
  properties_->ShowNothing();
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

std::vector<std::string> Window::FactoriesOf(const model::Graph& graph) const {
  std::set<std::string> all;
  for (const model::Graph::Element& e : graph.elements()) all.insert(e.factory);
  for (const model::Graph::Template& t : graph.templates()) {
    if (!graph.IsReference(t)) continue;
    if (const auto content = ContentOf(session_, t)) {
      for (const std::string& f : FactoriesOf(*content)) all.insert(f);
    }
  }
  return {all.begin(), all.end()};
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
  validation_->ShowText("Not validated yet");
  WithFactories(FactoriesOf(session_.graph()), [this] {
    ShowDocument();
    schedule_.DueNow();
    Schedule();
  });
}

// ---- validation and runs

void Window::Schedule() {
  if (schedule_.cancel_wanted() && token_) token_->Cancel();
  const auto in = schedule_.DueIn(os::Now());
  if (in) {
    validation_timer_.start(static_cast<int>(in->count()));
  } else {
    validation_timer_.stop();
  }
  Refresh();
}

void Window::Validate() {
  if (busy_ > 0) {
    validation_timer_.start(50);  // after what runs in the background
    return;
  }
  const int id = schedule_.Started();
  if (!ready_.ready || run_) {  // nothing can play it now
    schedule_.Finished(id);
    Refresh();
    return;
  }
  if (Empty(session_.graph())) {
    schedule_.Finished(id);
    validation_->ShowText("The canvas is empty");
    Refresh();
    return;
  }
  auto started = session_.StartValidation();
  if (const auto* why = std::get_if<std::string>(&started)) {
    schedule_.Finished(id);
    validation_->ShowText(*why);
    Refresh();
    return;
  }
  const auto job = std::make_shared<doc::ValidationJob>(
      std::get<doc::ValidationJob>(std::move(started)));
  auto token = std::make_shared<engine::CancelToken>();
  auto report = std::make_shared<engine::Report>();
  token_ = token;
  background_.Run(
      [this, job, token, report] {
        *report = doc::Play(library_, *job, *token);
      },
      [this, id, job, token, report] {
        if (token_ == token) token_.reset();
        if (!token->cancelled()) {
          if (const auto kept = session_.FinishValidation(*job, *report)) {
            validation_->Show(*kept);
            panes_->setCurrentWidget(validation_);  // an edit's answer
          }
        } else if (!schedule_.DueIn(os::Now())) {
          validation_->ShowText("Validation cancelled — press Validate");
        }
        schedule_.Finished(id);
        Schedule();
      });
  Refresh();
}

void Window::Run() {
  const auto plan = session_.PlayedPlan();
  if (const auto* why = std::get_if<std::string>(&plan)) {
    Say(*why);
    return;
  }
  log_->Clear();
  panes_->setCurrentWidget(log_);
  trend_.Clear();
  owners_ = session_.Owners();
  metrics_->Clear();
  canvas_->ShowNotes({});
  engine::RunOptions options;
  options.measure = true;  // a run is watched
  run_.emplace(library_.Run(std::get<model::Plan>(plan), {}, options,
                            std::make_shared<Observer>(this)));
  Refresh();
}

void Window::Sampled(const engine::MetricsSample& sample) {
  trend_.Add(sample);
  metrics_->Show(trend_);
  canvas_->ShowNotes(trend_.Notes(owners_));
}

void Window::RunFinished(const engine::RunResult& result) {
  log_->Finished(result);
  statusBar()->clearMessage();  // "Stopping…"
  if (run_) {
    // Its end is here; letting it go still waits for the engine, off the GUI.
    auto ended =
        std::make_shared<std::optional<engine::RunHandle>>(std::move(run_));
    run_.reset();
    background_.Run([ended] { ended->reset(); }, [] {});
  }
  Refresh();
}

// ---- files

bool Window::AskDiscard() {
  if (!session_.modified()) return true;
  const std::string& path = session_.path();
  switch (prompt_->AskSave(path.empty() ? "Untitled" : path)) {
    case qtui::SaveAnswer::kSave:
      return Save();
    case qtui::SaveAnswer::kDontSave:
      return true;
    case qtui::SaveAnswer::kCancel:
      return false;
  }
  return false;
}

void Window::New() {
  if (!AskDiscard()) return;
  session_.New();
  ListElements();
  Opened();
}

void Window::OpenAsked() {
  if (!AskDiscard()) return;
  if (const auto path = prompt_->AskOpenPath()) Open(*path);
}

void Window::Import() {
  const auto text = prompt_->AskLines(
      "Import gst-launch",
      "A gst-launch-1.0 command or pipeline; lines may go on with \\");
  if (!text) return;
  const std::string launch = doc::NormalizeLaunch(*text);
  if (launch.empty()) {
    prompt_->ShowError("There is no pipeline in it");
    return;
  }
  if (!AskDiscard()) return;
  auto imported =
      std::make_shared<std::variant<model::Imported, std::string>>();
  Busy(+1);
  background_.Run(
      [this, imported, launch] {
        *imported = library_.Import(launch, kImportProbeMs);
      },
      [this, imported] {
        Busy(-1);
        if (const auto* why = std::get_if<std::string>(&*imported)) {
          prompt_->ShowError("Cannot import it: " + *why);
          return;
        }
        session_.New();
        const model::Graph graph =
            doc::GraphOf(std::get<model::Imported>(*imported));
        session_.Edit([&](model::Graph& g) -> doc::Why {
          g = graph;
          return std::nullopt;
        });
        ListElements();
        Opened();
      });
}

bool Window::Save() {
  if (session_.path().empty()) return SaveAs();
  if (auto why = session_.Save("", false)) {
    prompt_->ShowError(*why);
    return false;
  }
  Refresh();
  return true;
}

bool Window::SaveAs() {
  const auto path = prompt_->AskSavePath();
  if (!path) return false;
  if (auto why = session_.Save(*path, true)) {  // the dialog asked about it
    prompt_->ShowError(*why);
    return false;
  }
  ListElements();  // the templates beside it
  Refresh();
  return true;
}

void Window::SaveTemplate() {
  const auto name = prompt_->AskName("Save as template", "Template name");
  if (!name) return;
  if (auto why = session_.SaveTemplate(*name, false)) {
    prompt_->ShowError(*why);
    return;
  }
  Say("Saved as template " + *name);
  ListElements();
}

void Window::Busy(int change) {
  busy_ += change;
  Refresh();
}

void Window::Say(const std::string& text) {
  statusBar()->showMessage(Q(text), kSayMs);
}

}  // namespace gps::ui
