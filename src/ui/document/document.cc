// document.cc – see document.h.
// SPDX-License-Identifier: MIT
#include "ui/document/document.h"

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <QApplication>
#include <QPoint>
#include <QPointF>
#include <QString>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include "commands/commands.h"
#include "doc/arrangement/arrangement.h"
#include "doc/backups/backups.h"
#include "doc/diagram/diagram.h"
#include "doc/editrules/editrules.h"
#include "doc/hotexit/hotexit.h"
#include "doc/panechoice/panechoice.h"
#include "doc/remedy/remedy.h"
#include "doc/session/session.h"
#include "doc/standing/standing.h"
#include "doc/view/view.h"
#include "engine/api/api.h"
#include "forge/trial/trial.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"
#include "os/clock/clock.h"
#include "qtui/dragged.h"
#include "ui/beginpage/beginpage.h"
#include "ui/canvas/canvas.h"
#include "ui/disknotice/disknotice.h"
#include "ui/dock/dock.h"
#include "ui/drawing/drawing.h"
#include "ui/editflow/editflow.h"
#include "ui/exportflow/exportflow.h"
#include "ui/fileflow/fileflow.h"
#include "ui/findbar/findbar.h"
#include "ui/inspector/inspector.h"
#include "ui/panes/livepane.h"
#include "ui/panes/logpane.h"
#include "ui/panes/problemspane.h"
#include "ui/runflow/runflow.h"
#include "ui/shareflow/shareflow.h"
#include "ui/stage/stage.h"

namespace gps::ui {

using commands::Command;
using doc::Pane;

Document::Document(Shared shared)
    : library_(shared.library),
      prompt_(shared.prompt),
      session_(library_, std::move(shared.template_libraries),
               std::move(shared.projects)),
      known_(shared.known),
      own_(std::move(shared.own)),
      serial_([] {
        static int last = 0;
        return ++last;
      }()),
      disk_(new DiskNotice(session_, [this] { return CanChange(); })),
      canvas_(new CanvasView),
      stage_(new Stage(canvas_, new FindBar(canvas_,
                                            [this]() -> const model::Graph& {
                                              return session_.graph();
                                            }))),
      dock_(new Dock(stage_)),
      problems_(new ProblemsPane),
      live_(new LivePane),
      log_(new LogPane),
      files_(
          session_, library_, prompt_, background_,
          {.opened =
               [this](FileFlow::From from) {
                 edits_.arrangement().Clear();  // of another document
                 const std::string& path = session_.path();
                 runs_.Hold(from == FileFlow::From::kLink ||
                            (!path.empty() && !IsEmpty() && !known_.Has(path)));
                 Opened(from == FileFlow::From::kCommand);
                 emit FileChanged();
               },
           .refused = [this] { emit NothingCame(); },
           .saved =
               [this] {
                 Know();
                 emit FileChanged();       // Save As: another folder
                 emit TemplatesChanged();  // or a template was written
                 emit StateChanged();
               },
           .busy = [this](int change) { Busy(change); },
           .say = [this](const std::string& text) { emit Said(text); },
           .changed_on_disk =
               [this] {
                 disk_->Look();
                 emit Said("Not saved: another program changed the file.");
               }}),
      edits_(session_, library_, prompt_, background_, *canvas_,
             {.busy = [this](int change) { Busy(change); },
              .say = [this](const std::string& text) { emit Said(text); },
              .changed = [this] { Changed(); },
              .selected =
                  [this] {
                    ShowSelection();
                    emit StateChanged();
                  },
              .running = [this] { return runs_.running(); },
              .pasted =
                  [this](const std::string& text) {
                    const bool takes = FileFlow::Takes(text);
                    if (takes) emit Pasted(text);
                    return takes;
                  }}),
      runs_(session_, library_, background_,
            {*problems_, *log_, *live_, *canvas_},
            std::move(shared.engine_ready), [this] { return busy_ > 0; }),
      exports_(session_, library_, prompt_, background_, *log_,
               std::move(shared.packaging),
               {.busy = [this](int change) { Busy(change); },
                .say = [this](const std::string& text) { emit Said(text); }}),
      shares_(session_, prompt_, std::move(shared.home),
              {.drawn = [this] { return canvas_->Picture(); },
               .name = [this] { return name(); },
               .say = [this](const std::string& text) { emit Said(text); }}) {
  if (shared.backups) {
    hot_exit_.emplace(*shared.backups);
    backup_timer_.setSingleShot(true);
    connect(&backup_timer_, &QTimer::timeout, this, [this] { WriteBackup(); });
    connect(this, &Document::StateChanged, this, [this] {
      const os::Moment now = os::Now();
      hot_exit_->Changed(now);
      backup_timer_.start(*hot_exit_->DueIn(now));
    });
  }
  canvas_->SetPlacer([this](const model::Graph& graph,
                            const std::map<std::string, doc::BoxSize>& sizes,
                            double width) {
    doc::Arrangement& arrangement = edits_.arrangement();
    const doc::Places places = arrangement.Place(graph, sizes, width);
    return Layout{places, arrangement.ByHand()};
  });
  Lay();
  Connect();
  ConnectInspector();
  ShowDocument();
}

Document::~Document() { End(); }

void Document::Lay() {
  dock_->Add(Pane::kProblems, "Problems", "What the last check found",
             problems_);
  dock_->Add(Pane::kLive, "Live", "How fast each element works, while it runs",
             live_);
  dock_->Add(Pane::kLog, "Log", "What the last run said", log_);
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);
  layout->addWidget(disk_);
  layout->addWidget(dock_, 1);
}

void Document::Choose(const std::function<void(doc::PaneChoice&)>& what) {
  what(pane_);
  dock_->Open(pane_.Open());
}

void Document::Connect() {
  connect(this, &Document::StateChanged, disk_, [this] { disk_->Follow(); });
  connect(disk_, &DiskNotice::Said, this,
          [this](const std::string& text) { emit Said(text); });
  connect(disk_, &DiskNotice::Settled, this, [this] { emit StateChanged(); });
  connect(disk_, &DiskNotice::Taken, this, [this] {
    Replaced([] {});
    emit FileChanged();
    emit TemplatesChanged();  // it may be one that others refer to
  });
  connect(dock_, &Dock::Pressed, this, [this](Pane pane) {
    Choose([pane](doc::PaneChoice& p) { p.Press(pane); });
  });
  connect(dock_, &Dock::Toggled, this, [this] { Do(Command::kTogglePane); });
  connect(dock_, &Dock::CancelWanted, this, [this] { emit CancelWanted(); });
  connect(&runs_, &RunFlow::Changed, this, [this] { emit StateChanged(); });
  connect(&runs_, &RunFlow::Ticked, this, [this] { emit Ticked(); });
  connect(&runs_, &RunFlow::Checked, this, [this](bool asked, bool problems) {
    Choose([&](doc::PaneChoice& p) { p.Checked(asked, problems); });
    // What flowed, beside the link; not under a hand that types.
    if (std::holds_alternative<model::SrcPadKey>(canvas_->selection()) &&
        !inspector().isAncestorOf(QApplication::focusWidget())) {
      ShowSelection();
    }
  });
  connect(&runs_, &RunFlow::RunBegan, this,
          [this] { Choose([](doc::PaneChoice& p) { p.RunBegan(); }); });
  connect(canvas_, &CanvasView::Selected, this, [this](const Selection&) {
    ShowSelection();
    emit StateChanged();
  });
  connect(canvas_, &CanvasView::LetGo, this, [this] { ShowSelection(); });
  connect(canvas_, &CanvasView::LinkWanted, this,
          [this](const std::string& src, const std::string& src_pad,
                 const std::string& sink, const std::string& sink_pad) {
            edits_.Connect({src, src_pad, sink, sink_pad});
          });
  connect(canvas_, &CanvasView::Dropped, this,
          [this](const qtui::Dragged& what, const Selection& on, QPointF at) {
            edits_.Drop(what, on, at);
          });
  connect(canvas_, &CanvasView::Moved, this,
          [this](const Boxes& boxes, double dx, double dy) {
            edits_.Move(boxes, dx, dy);
            emit StateChanged();  // it can be undone
          });
  connect(canvas_, &CanvasView::FollowWanted, this,
          [this](const std::string& box, const std::string& pad) {
            emit FollowWanted(box, pad);
          });
  connect(canvas_, &CanvasView::MenuWanted, this,
          [this](const QPoint& at) { emit MenuWanted(at); });
  connect(&stage_->begin(), &BeginPage::TestPictureWanted, this, [this] {
    files_.Begin(forge::TestPicture() + " ! videoconvert ! autovideosink");
  });
  connect(&stage_->begin(), &BeginPage::OwnWanted, this,
          [this] { emit OwnWanted(); });
  connect(&stage_->begin(), &BeginPage::OpenWanted, this,
          [this] { emit FileWanted(); });
  connect(&stage_->find(), &FindBar::Turned, this, [this] {
    ShowSelection();
    emit StateChanged();
  });
  connect(canvas_, &CanvasView::DeleteWanted, this,
          [this] { Do(Command::kDelete); });
  connect(canvas_, &CanvasView::OpenWanted, this,
          [this](const std::string& box) { OpenTemplate(box); });
  connect(problems_, &ProblemsPane::ElementClicked, this,
          [this](const std::string& element) { GoTo(element); });
  connect(problems_, &ProblemsPane::RemedyWanted, this,
          [this](const doc::Remedy& remedy) { edits_.Mend(remedy, [] {}); });
  problems_->OfferAsking();
  connect(problems_, &ProblemsPane::AskWanted, this,
          [this] { emit AskWanted(); });
  connect(problems_, &ProblemsPane::Said, this,
          [this](const std::string& text) { emit Said(text); });
  connect(live_, &LivePane::ElementClicked, this,
          [this](const std::string& element) { GoTo(element); });
  connect(live_, &LivePane::WayWanted, this, [this] { MendAndRun(); });
  connect(&runs_, &RunFlow::RunEnded, this, &Document::RunEnded);
  connect(&runs_, &RunFlow::RunEnded, this, [this] {
    if (const auto remedy = std::exchange(mending_, std::nullopt)) {
      edits_.Mend(*remedy, [this] { Do(Command::kRun); });
    }
  });
}

void Document::ConnectInspector() {
  Inspector* form = &inspector();
  connect(form, &Inspector::Changed, this,
          [this](const std::string& property,
                 const std::optional<std::string>& value) {
            edits_.SetProperty(property, value);
          });
  connect(form, &Inspector::ParameterWanted, this,
          [this](const std::string& p) { edits_.AddParameter(p); });
  connect(form, &Inspector::ParameterUnwanted, this,
          [this](const std::string& name) { edits_.RemoveParameter(name); });
  connect(form, &Inspector::CapsChanged, this,
          [this](const std::string& caps) { edits_.SetCaps(caps); });
  connect(form, &Inspector::SinkPadChanged, this,
          [this](const std::string& property,
                 const std::optional<std::string>& value) {
            edits_.SetSinkPadProperty(property, value);
          });
  connect(form, &Inspector::OpenWanted, this, [this] {
    if (const auto* box = std::get_if<std::string>(&canvas_->selection())) {
      OpenTemplate(*box);
    }
  });
  connect(stage_, &Stage::Closed, this, [this] {
    canvas_->Select(std::monostate{});
    ShowSelection();
    emit StateChanged();
  });
}

Inspector& Document::inspector() const { return stage_->inspector(); }

void Document::GoTo(const std::string& element) {
  const auto owners = session_.Owners();  // a template's member
  const auto owner = owners.find(element);
  canvas_->Select(owner == owners.end() ? element : owner->second);
  ShowSelection();
  emit StateChanged();
}

void Document::OpenTemplate(const std::string& box) {
  if (const auto path = doc::TemplatePathOf(session_, box)) {
    emit OpenWanted(*path);
  }
}

void Document::Do(Command command) {
  switch (command) {
    case Command::kSave:
      files_.Save();
      break;
    case Command::kSaveAs:
      files_.SaveAs();
      break;
    case Command::kSaveTemplate:
      files_.SaveTemplate();
      break;
    case Command::kExport:
      exports_.Export();
      break;
    case Command::kFind:
      stage_->find().Open();
      break;
    case Command::kSelectAll:
      canvas_->SelectAll();
      canvas_->setFocus();
      break;
    case Command::kSetOutside:
      canvas_->Select(std::monostate{});
      ShowSelection();
      stage_->ListOutside();
      break;
    case Command::kValidate:
      runs_.Ask();
      Know();
      break;
    case Command::kRun:
      if (const auto why = runs_.Run()) emit Said(*why);
      break;
    case Command::kStop:
      runs_.Stop();
      break;
    case Command::kTogglePane:
      Choose([](doc::PaneChoice& p) { p.Toggle(); });
      break;
    case Command::kZoomIn:
      canvas_->ZoomBy(+1);
      break;
    case Command::kZoomOut:
      canvas_->ZoomBy(-1);
      break;
    case Command::kActualSize:
      canvas_->Zoom(1);
      break;
    case Command::kFit:
      canvas_->Fit();
      break;
    default:
      if (!shares_.Do(command)) edits_.Do(command);
      break;
  }
  emit StateChanged();
}

void Document::Fill(commands::State& s) const {
  s.empty = IsEmpty();
  s.can_undo = edits_.CanUndo();
  s.can_redo = edits_.CanRedo();
  s.has_selection =
      !std::holds_alternative<std::monostate>(canvas_->selection());
  s.has_box = !BoxesIn(canvas_->selection()).empty();
  s.by_hand = edits_.arrangement().ByHand();
  s.validating = runs_.validating();
  s.running = runs_.running();
  s.busy = busy_ > 0;
  s.reading = files_.Reading();
  if (const auto& v = session_.validation()) {
    s.verdict = v->report.status != engine::Report::Status::kOk
                    ? commands::Verdict::kProblem
                : v->report.part     ? commands::Verdict::kPart
                : v->report.complete ? commands::Verdict::kReady
                                     : commands::Verdict::kIncomplete;
  }
}

doc::Standing Document::StandingFor(const commands::State& state,
                                    const std::string& work) const {
  doc::Facts facts;
  facts.state = state;
  facts.work = !work.empty()      ? work
               : exporting()      ? "Exporting"
               : files_.Reading() ? "Reading the command"
                                  : "";
  runs_.Fill(facts);
  return doc::StandingOf(facts);
}

void Document::Opened(bool look) {
  if (!runs_.held()) problems_->Show({}, "Not checked yet: press Check.");
  const auto needed = doc::FactoriesOf(session_, session_.graph());
  edits_.WithFactories(needed, [this, look] {
    ShowDocument();
    canvas_->Open();
    runs_.CheckNow(look);
  });
}

void Document::Restore(const doc::Backup& backup) {
  if (auto why = session_.Restore(backup.path, backup.text, backup.file_text)) {
    emit Said("Cannot reopen the backup " + backup.id + ": " + *why);
    return;
  }
  if (hot_exit_) hot_exit_->ContinueFrom(backup.id);
  edits_.arrangement().Clear();
  runs_.Hold(backup.held);
  Opened();
  emit FileChanged();
  emit StateChanged();
}

void Document::BackTo(const std::string& version, const std::string& when) {
  const std::string why =
      CanChange() ? session_.BackTo(version).value_or("")
                  : "Not now: the pipeline runs, or the studio is at work.";
  if (!why.empty()) {
    emit Said(why);
    return;
  }
  Replaced([this, when] {
    canvas_->Fit();
    emit Said("Back to how it was until " + when +
              ". Save keeps it, Ctrl+Z undoes it.");
  });
}

void Document::Become(const model::Graph& graph) {
  const bool empty = IsEmpty();
  session_.Edit([&](model::Graph& g) -> doc::Why {
    g = graph;
    return std::nullopt;
  });
  Replaced([this, empty] {
    if (empty) canvas_->Fit();
  });
}

bool Document::CanChange() const {
  return commands::WhyOff(Command::kDelete, {.has_selection = true,
                                             .running = runs_.running(),
                                             .busy = busy_ > 0})
      .empty();
}

void Document::Replaced(std::function<void()> then) {
  edits_.arrangement().Edited();
  // It may have elements this one had not.
  edits_.WithFactories(doc::FactoriesOf(session_, session_.graph()),
                       [this, then = std::move(then)] {
                         Changed();
                         then();
                       });
}

bool Document::KeepBackup() { return hot_exit_ && WriteBackup(); }

void Document::Know() {
  if (!runs_.held()) known_.Add(session_.path());
}

void Document::DropBackup() {
  if (!hot_exit_) return;
  backup_timer_.stop();
  hot_exit_->Drop();
}

bool Document::WriteBackup() {
  backup_timer_.stop();
  const auto why = hot_exit_->Write(session_, runs_.held());
  if (why) emit Said("Not backed up: " + *why);
  return !why;
}

std::optional<std::string> Document::OfferOf(const std::string& box,
                                             const std::string& pad) const {
  return doc::OfferOf(session_, library_, box, pad);
}

void Document::End() {
  exports_.Cancel();
  files_.Cancel();
  runs_.EndNow();
}

void Document::ReadTemplates() {
  if (session_.graph().templates().empty() || runs_.running()) return;
  Changed();
}

void Document::ReadCatalog() {
  if (!runs_.running()) Opened();
}

void Document::Cancel() {
  runs_.Cancel();
  exports_.Cancel();
  files_.Cancel();
}

std::string Document::name() const {
  const std::string& path = session_.path();
  if (!path.empty()) return path.substr(path.rfind('/') + 1);
  return number_ > 1 ? "Untitled " + std::to_string(number_) : "Untitled";
}

bool Document::IsEmpty() const {
  const model::Graph& g = session_.graph();
  return g.elements().empty() && g.templates().empty();
}

bool Document::untouched() const {
  return session_.path().empty() && !session_.modified() && IsEmpty();
}

bool Document::idle() const { return busy_ == 0 && runs_.idle(); }

void Document::MendAndRun() {
  const auto remedy = runs_.Help();
  if (!remedy) return;
  if (runs_.running()) {
    mending_ = remedy;
    runs_.Stop();
  } else {
    edits_.Mend(*remedy, [this] { Do(Command::kRun); });
  }
}

void Document::Changed() {
  ShowDocument();
  Choose([](doc::PaneChoice& p) { p.Edited(); });
  runs_.Edited();
}

void Document::ShowDocument() {
  runs_.Forget();  // a run's numbers are of the document it ran
  canvas_->Show(session_.graph(), doc::PadsOf(session_, library_),
                doc::KindsOf(session_, library_, own_()));
  stage_->find().Again();
  ShowSelection();
  emit StateChanged();
}

void Document::ShowSelection() {
  if (canvas_->held()) return;  // nothing comes under a hand that drags
  const Selection& s = canvas_->selection();
  doc::Shown shown;
  if (const auto* box = std::get_if<std::string>(&s)) {
    shown = doc::BoxShows(session_, library_, *box, own_());
  } else if (const auto* link = std::get_if<model::SrcPadKey>(&s)) {
    shown = doc::LinkShows(session_, library_, *link);
  }
  stage_->Show(shown, doc::ParametersOf(session_));
}

void Document::Busy(int change) {
  busy_ += change;
  emit StateChanged();
}

}  // namespace gps::ui
