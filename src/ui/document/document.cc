// document.cc – see document.h.
// SPDX-License-Identifier: MIT
#include "ui/document/document.h"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <QApplication>
#include <QClipboard>
#include <QPoint>
#include <QPointF>
#include <QString>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QWidget>
#include <Qt>

#include "commands/commands.h"
#include "doc/arrangement/arrangement.h"
#include "doc/backups/backups.h"
#include "doc/conffile/conffile.h"
#include "doc/diagram/diagram.h"
#include "doc/editrules/editrules.h"
#include "doc/hotexit/hotexit.h"
#include "doc/session/session.h"
#include "doc/view/view.h"
#include "engine/api/api.h"
#include "forge/trial/trial.h"
#include "layoutengine/layoutengine.h"
#include "model/capswords/capswords.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"
#include "os/clock/clock.h"
#include "qtui/dragged.h"
#include "qtui/splitter.h"
#include "ui/canvas/canvas.h"
#include "ui/disknotice/disknotice.h"
#include "ui/drawer/propertyform.h"
#include "ui/exportflow/exportflow.h"
#include "ui/fileflow/fileflow.h"
#include "ui/panes/logpane.h"
#include "ui/panes/metricspane.h"
#include "ui/panes/validationpane.h"
#include "ui/runflow/runflow.h"

namespace gps::ui {
namespace {

using commands::Command;

// What a selection shows (doc.view), drawn in the form.
void ShowIn(PropertyForm& form, const doc::Shown& shown) {
  if (const auto* e = std::get_if<doc::ElementView>(&shown)) {
    form.ShowElement(e->name, e->info, e->values, e->outside);
  } else if (const auto* r = std::get_if<doc::ReferenceView>(&shown)) {
    form.ShowTemplate(r->id, r->template_name, r->parameters, r->values,
                      r->outside);
  } else if (const auto* l = std::get_if<doc::LinkView>(&shown)) {
    form.ShowLink(l->title, l->caps, l->sink_pad, l->values,
                  model::WordsOf(l->flowed).all);
  } else {
    form.ShowNothing();
  }
}

doc::Why Problem(std::variant<doc::Editor::Added, std::string> added) {
  if (auto* why = std::get_if<std::string>(&added)) return *why;
  return std::nullopt;
}

}  // namespace

Document::Document(Shared shared)
    : library_(shared.library),
      prompt_(shared.prompt),
      properties_(shared.properties),
      session_(library_, std::move(shared.template_libraries),
               std::move(shared.projects)),
      serial_([] {
        static int last = 0;
        return ++last;
      }()),
      disk_(new DiskNotice(session_, [this] { return CanChange(); })),
      canvas_(new CanvasView),
      validation_(new ValidationPane),
      log_(new LogPane),
      metrics_(new MetricsPane),
      panes_(new QTabWidget),
      files_(session_, library_, prompt_, background_,
             {.opened =
                  [this] {
                    arrangement_.Clear();  // of another document
                    Opened();
                    emit FileChanged();
                  },
              .saved =
                  [this] {
                    emit FileChanged();       // Save As: another folder
                    emit TemplatesChanged();  // or a template was written
                    emit StateChanged();
                  },
              .busy = [this](int change) { Busy(change); },
              .say = [this](const std::string& text) { emit Said(text); },
              .changed_on_disk =
                  [this] {
                    disk_->Look();
                    emit Said("Not saved: another program changed the file");
                  }}),
      runs_(session_, library_, background_,
            {*panes_, *validation_, *log_, *metrics_, *canvas_},
            std::move(shared.engine_ready), [this] { return busy_ > 0; }),
      exports_(session_, library_, prompt_, background_, *panes_, *log_,
               std::move(shared.packaging),
               {.busy = [this](int change) { Busy(change); },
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
                            const std::map<std::string, doc::BoxSize>& sizes) {
    const doc::Places places = arrangement_.Place(graph, sizes);
    return Layout{places, arrangement_.ByHand()};
  });
  Lay();
  Connect();
  ShowDocument();
}

Document::~Document() { End(); }

void Document::Lay() {
  panes_->addTab(validation_, "Validation");
  panes_->addTab(log_, "Log");
  panes_->addTab(metrics_, "Metrics");
  auto* split = new qtui::Splitter(Qt::Vertical);
  split->addWidget(canvas_);
  split->addWidget(panes_);
  split->setStretchFactor(0, 3);
  split->setStretchFactor(1, 1);
  split->setSizes({600, 200});  // the canvas first, whatever they ask for
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);
  layout->addWidget(disk_);
  layout->addWidget(split);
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
  connect(&runs_, &RunFlow::Changed, this, [this] { emit StateChanged(); });
  connect(&runs_, &RunFlow::Validated, this, [this] {
    // What flowed, beside the link; not under a hand that types.
    if (std::holds_alternative<model::SrcPadKey>(canvas_->selection()) &&
        !properties_.isAncestorOf(QApplication::focusWidget())) {
      ShowSelection();
    }
  });
  connect(&runs_, &RunFlow::RunEnded, this, [this] { emit RunEnded(); });
  connect(canvas_, &CanvasView::Selected, this, [this](const Selection&) {
    ShowSelection();
    emit StateChanged();
  });
  connect(canvas_, &CanvasView::LinkWanted, this,
          [this](const std::string& src, const std::string& src_pad,
                 const std::string& sink, const std::string& sink_pad) {
            Edit([&](doc::Editor& e) {
              return e.Connect({src, src_pad, sink, sink_pad}, "");
            });
          });
  connect(canvas_, &CanvasView::Dropped, this,
          [this](const qtui::Dragged& what, const Selection& on, QPointF at) {
            Take(what, on, at);
          });
  connect(canvas_, &CanvasView::Moved, this,
          [this](const Boxes& boxes, double dx, double dy) {
            arrangement_.Move(session_.at(), boxes, dx, dy);
            emit StateChanged();  // it can be undone
          });
  connect(canvas_, &CanvasView::FollowWanted, this,
          [this](const std::string& box, const std::string& pad) {
            emit FollowWanted(box, pad);
          });
  connect(canvas_, &CanvasView::MenuWanted, this,
          [this](const QPoint& at) { emit MenuWanted(at); });
  connect(canvas_, &CanvasView::BeginWanted, this, [this] {
    files_.Begin(forge::TestPicture() + " ! videoconvert ! autovideosink");
  });
  connect(canvas_, &CanvasView::OwnWanted, this, [this] { emit OwnWanted(); });
  connect(canvas_, &CanvasView::DeleteWanted, this,
          [this] { Do(Command::kDelete); });
  connect(canvas_, &CanvasView::OpenWanted, this,
          [this](const std::string& box) {
            if (const auto path = doc::TemplatePathOf(session_, box)) {
              emit OpenWanted(*path);
            }
          });
  connect(validation_, &ValidationPane::ElementClicked, this,
          [this](const std::string& element) {
            const auto owners = session_.Owners();  // a template's member
            const auto owner = owners.find(element);
            canvas_->Select(owner == owners.end() ? element : owner->second);
            ShowSelection();
            emit StateChanged();
          });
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
    case Command::kUndo:
      Undo();
      break;
    case Command::kRedo:
      Redo();
      break;
    case Command::kCut:
      Copy();
      Delete();
      break;
    case Command::kCopy:
      Copy();
      break;
    case Command::kPaste:
      Paste();
      break;
    case Command::kDuplicate: {
      const Boxes boxes = BoxesIn(canvas_->selection());
      AddCopies([&](doc::Editor& e) { return e.Duplicate(boxes); });
      break;
    }
    case Command::kDelete:
      Delete();
      break;
    case Command::kSelectAll:
      canvas_->SelectAll();
      canvas_->setFocus();
      break;
    case Command::kArrange:
      arrangement_.LayOut(session_.at());
      canvas_->Redraw();
      break;
    case Command::kValidate:
      runs_.ValidateNow();
      break;
    case Command::kRun:
      if (const auto why = runs_.Run()) emit Said(*why);
      break;
    case Command::kStop:
      runs_.Stop();
      emit Said("Stopping…");
      break;
    default:  // the window's
      break;
  }
  emit StateChanged();
}

void Document::Undo() {
  if (arrangement_.CanUndo(session_.at())) {
    arrangement_.Undo();
    canvas_->Redraw();
    return;
  }
  session_.Undo();
  Changed();
}

void Document::Redo() {
  if (arrangement_.CanRedo(session_.at())) {
    arrangement_.Redo();
    canvas_->Redraw();
    return;
  }
  session_.Redo();
  Changed();
}

// On the clipboard a part is .conf text: another tab, another studio and
// gps-edit read it.
void Document::Copy() const {
  const Boxes boxes = BoxesIn(canvas_->selection());
  QApplication::clipboard()->setText(QString::fromStdString(
      doc::WriteConf(doc::PartOf(session_.graph(), boxes))));
}

void Document::Paste() {
  const auto read =
      doc::ReadConf(QApplication::clipboard()->text().toStdString());
  const auto* part = std::get_if<model::Graph>(&read);
  if (!part) {
    emit Said(
        "Nothing to paste: no elements were copied. A gst-launch line goes in "
        "with File > New from gst-launch");
    return;
  }
  WithFactories(doc::FactoriesOf(session_, *part), [this, part = *part] {
    AddCopies([&](doc::Editor& e) { return e.Append(part); });
  });
}

void Document::AddCopies(const Adding& add) {
  Boxes made;
  Edit([&](doc::Editor& e) -> doc::Why {
    const auto added = add(e);
    if (const auto* why = std::get_if<std::string>(&added)) return *why;
    const auto& names = std::get<doc::Editor::Added>(added).names;
    made.insert(names.begin(), names.end());
    return std::nullopt;
  });
  if (made.empty()) return;
  canvas_->Select(Of(made));
  ShowSelection();
  emit StateChanged();
}

void Document::Delete() {
  const Selection selection = canvas_->selection();
  if (const auto* key = std::get_if<model::SrcPadKey>(&selection)) {
    Edit([&](doc::Editor& e) {
      return e.Disconnect(key->element, model::PadText(*key));
    });
    return;
  }
  Edit([&](doc::Editor& e) -> doc::Why {
    for (const std::string& box : BoxesIn(selection)) {
      if (auto why = e.Remove(box, false)) return why;
    }
    return std::nullopt;
  });
}

void Document::Fill(commands::State& s) const {
  const model::Graph& g = session_.graph();
  s.empty = g.elements().empty() && g.templates().empty();
  s.can_undo = session_.CanUndo() || arrangement_.CanUndo(session_.at());
  s.can_redo = session_.CanRedo() || arrangement_.CanRedo(session_.at());
  s.has_selection =
      !std::holds_alternative<std::monostate>(canvas_->selection());
  s.has_box = !BoxesIn(canvas_->selection()).empty();
  s.by_hand = arrangement_.ByHand();
  s.validating = runs_.validating();
  s.running = runs_.running();
  s.busy = busy_ > 0;
  if (const auto& v = session_.validation()) {
    s.verdict = v->report.status != engine::Report::Status::kOk
                    ? commands::Verdict::kProblem
                : v->report.complete ? commands::Verdict::kReady
                                     : commands::Verdict::kIncomplete;
  }
}

void Document::Opened() {
  validation_->ShowText("Not validated yet");
  WithFactories(doc::FactoriesOf(session_, session_.graph()), [this] {
    ShowDocument();
    runs_.ValidateNow();
  });
}

void Document::Restore(const doc::Backup& backup) {
  if (auto why = session_.Restore(backup.path, backup.text, backup.file_text)) {
    emit Said("Cannot reopen the backup " + backup.id + ": " + *why);
    return;
  }
  if (hot_exit_) hot_exit_->ContinueFrom(backup.id);
  arrangement_.Clear();
  Opened();
  emit FileChanged();
  emit StateChanged();
}

void Document::BackTo(const std::string& version, const std::string& when) {
  const std::string why =
      CanChange() ? session_.BackTo(version).value_or("")
                  : "Not now: the pipeline runs, or the studio is busy";
  if (!why.empty()) {
    emit Said(why);
    return;
  }
  Replaced([this, when] {
    canvas_->Fit();
    emit Said("Back to how it was until " + when +
              ". Save keeps it, Ctrl+Z undoes it");
  });
}

void Document::Become(const model::Graph& graph) {
  const bool empty = session_.graph().elements().empty() &&
                     session_.graph().templates().empty();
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
  arrangement_.Edited();
  // It may have elements this one had not.
  WithFactories(doc::FactoriesOf(session_, session_.graph()),
                [this, then = std::move(then)] {
                  Changed();
                  then();
                });
}

void Document::KeepBackup() {
  if (hot_exit_) WriteBackup();
}

void Document::DropBackup() {
  if (!hot_exit_) return;
  backup_timer_.stop();
  hot_exit_->Drop();
}

void Document::WriteBackup() {
  backup_timer_.stop();
  if (auto why = hot_exit_->Write(session_)) {
    emit Said("Not backed up: " + *why);
  }
}

void Document::SetCurrent(bool current) {
  current_ = current;
  ShowSelection();
}

void Document::AddFactory(const std::string& factory,
                          std::optional<QPointF> near) {
  WithFactories({factory}, [this, factory, near] {
    if (near) arrangement_.PutNext(layoutengine::Placed{near->x(), near->y()});
    Edit([&](doc::Editor& e) { return Problem(e.Add(factory, {})); });
    arrangement_.PutNext(std::nullopt);
  });
}

void Document::AddAfter(const std::string& factory, const std::string& box,
                        const std::string& pad, bool or_alone) {
  WithFactories({factory}, [this, factory, box, pad, or_alone] {
    const doc::Why why = Put([&](doc::Editor& e) {
      return Problem(e.AddAfter(factory, {}, box, pad));
    });
    if (!why) return;
    if (!or_alone) {
      emit Said(*why);
      return;
    }
    Edit([&](doc::Editor& e) { return Problem(e.Add(factory, {})); });
    emit Said("Added, but not linked: " + *why);
  });
}

std::optional<std::string> Document::OfferOf(const std::string& box,
                                             const std::string& pad) const {
  return doc::OfferOf(session_, library_, box, pad);
}

void Document::Take(const qtui::Dragged& what, const Selection& on,
                    QPointF at) {
  if (what.is_template) {
    AddTemplate(what.name);
  } else if (const auto* box = std::get_if<std::string>(&on)) {
    AddAfter(what.name, *box, "", true);
  } else if (const auto* link = std::get_if<model::SrcPadKey>(&on)) {
    AddAfter(what.name, link->element, model::PadText(*link), true);
  } else {
    AddFactory(what.name, at);
  }
}

void Document::AddTemplate(const std::string& name) {
  const auto content = session_.templates()(name);
  const auto* g = std::get_if<model::Graph>(&content);
  WithFactories(
      g ? doc::FactoriesOf(session_, *g) : std::vector<std::string>{},
      [this, name] {
        Edit([&](doc::Editor& e) { return Problem(e.AddTemplate(name, {})); });
      });
}

void Document::SetProperty(const std::string& property,
                           const std::optional<std::string>& value) {
  const auto* id = std::get_if<std::string>(&canvas_->selection());
  if (!id) return;
  const std::string element = *id;
  Edit([&](doc::Editor& e) {
    return e.SetProperties(element, {{property, value}});
  });
}

void Document::AddParameter(const std::string& property) {
  const auto* id = std::get_if<std::string>(&canvas_->selection());
  if (!id) return;
  const std::string element = *id;
  const doc::Values taken = doc::ParametersOf(session_);
  const auto name = prompt_.AskName(
      "Set " + property + " from outside",
      "The parameter's name, as in: gps-run <file> <name>=<value>",
      taken.contains(property) ? element + "_" + property : property);
  if (!name) return;
  if (taken.contains(*name)) {
    prompt_.ShowError("There is a parameter named " + *name +
                      " already: it sets " + taken.at(*name));
    return;
  }
  Edit([&](doc::Editor& e) { return e.Expose(*name, element, property); });
}

void Document::RemoveParameter(const std::string& name) {
  Edit([&](doc::Editor& e) { return e.Unexpose(name); });
}

void Document::SetCaps(const std::string& caps) {
  const auto* key = std::get_if<model::SrcPadKey>(&canvas_->selection());
  if (!key) return;
  const model::SrcPadKey link = *key;
  Edit([&](doc::Editor& e) {
    return e.SetCaps(link.element, model::PadText(link), caps);
  });
}

void Document::SetSinkPadProperty(const std::string& property,
                                  const std::optional<std::string>& value) {
  const auto* key = std::get_if<model::SrcPadKey>(&canvas_->selection());
  if (!key) return;
  const model::SrcPadKey link = *key;
  Edit([&](doc::Editor& e) {
    return e.SetSinkPadProperties(link.element, model::PadText(link),
                                  {{property, value}});
  });
}

void Document::End() {
  exports_.Cancel();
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
}

std::string Document::name() const {
  const std::string& path = session_.path();
  if (!path.empty()) return path.substr(path.rfind('/') + 1);
  return number_ > 1 ? "Untitled " + std::to_string(number_) : "Untitled";
}

bool Document::untouched() const {
  const model::Graph& g = session_.graph();
  return session_.path().empty() && !session_.modified() &&
         g.elements().empty() && g.templates().empty();
}

bool Document::idle() const { return busy_ == 0 && runs_.idle(); }

doc::Why Document::Put(const Change& change) {
  // The canvas takes the mouse during a run: boxes may be moved then.
  if (std::string why =
          commands::WhyOff(Command::kDelete,
                           {.has_selection = true, .running = runs_.running()});
      !why.empty()) {
    return why;
  }
  doc::Why why = session_.Edit([&](model::Graph& g) {
    doc::Editor editor(g, library_, session_.templates());
    return change(editor);
  });
  if (!why) {
    arrangement_.Edited();
    Changed();
  }
  return why;
}

void Document::Edit(const Change& change) {
  if (const auto why = Put(change)) {
    emit Said(*why);
    emit StateChanged();
  }
}

void Document::Changed() {
  ShowDocument();
  runs_.Edited();
}

void Document::ShowDocument() {
  runs_.Forget();  // a run's numbers are of the document it ran
  canvas_->Show(session_.graph(), doc::PadsOf(session_, library_));
  ShowSelection();
  emit StateChanged();
}

void Document::ShowSelection() {
  if (current_) {
    const Selection& s = canvas_->selection();
    if (const auto* box = std::get_if<std::string>(&s)) {
      ShowIn(properties_, doc::BoxShows(session_, library_, *box));
    } else if (const auto* link = std::get_if<model::SrcPadKey>(&s)) {
      ShowIn(properties_, doc::LinkShows(session_, library_, *link));
    } else if (const auto* several = std::get_if<Boxes>(&s)) {
      properties_.ShowSeveral(static_cast<int>(several->size()));
    } else {
      properties_.ShowNothing(doc::ParametersOf(session_));
    }
  }
}

void Document::WithFactories(const std::vector<std::string>& factories,
                             std::function<void()> then) {
  auto waiting = std::make_shared<Waiting>(Waiting{std::move(then)});
  waiting_.push_back(waiting);
  const std::vector<std::string> missing = library_.Missing(factories);
  if (missing.empty()) {
    waiting->ready = true;
    RunReady();
    return;
  }
  Busy(+1);
  background_.Run([this, missing] { library_.Prefetch(missing); },
                  [this, waiting] {
                    Busy(-1);
                    waiting->ready = true;
                    RunReady();
                  });
}

void Document::RunReady() {
  while (!waiting_.empty() && waiting_.front()->ready) {
    const std::function<void()> then = std::move(waiting_.front()->then);
    waiting_.pop_front();
    then();
  }
}

void Document::Busy(int change) {
  busy_ += change;
  emit StateChanged();
}

}  // namespace gps::ui
