// runflow.cc – see runflow.h.
// SPDX-License-Identifier: MIT
#include "ui/runflow/runflow.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include <QMetaObject>
#include <QObject>
#include <QString>
#include <QTabWidget>
#include <Qt>

#include "doc/session/session.h"
#include "doc/trend/trend.h"
#include "doc/view/view.h"
#include "engine/api/api.h"
#include "model/capswords/capswords.h"
#include "model/graph/graph.h"
#include "model/plan/plan.h"
#include "os/clock/clock.h"
#include "qtui/background.h"
#include "ui/canvas/canvas.h"
#include "ui/panes/logpane.h"
#include "ui/panes/metricspane.h"
#include "ui/panes/validationpane.h"

namespace gps::ui {
namespace {

constexpr int kAfterBusyMs = 50;  // a due validation looks again
constexpr int kLongMs = 3000;     // a validation that takes this says why

bool Empty(const model::Graph& g) {
  return g.elements().empty() && g.templates().empty();
}

// What each link carried, in words.
LinkNotes WordsOnLinks(const doc::Session& session) {
  LinkNotes notes;
  for (const auto& [src, caps] : doc::FlowsOf(session)) {
    const model::CapsWords words = model::WordsOf(caps);
    std::string help = "<b>What flowed here when it was last checked</b>";
    for (const auto& [what, value] : words.all) {
      help += "<br>" + QString::fromStdString(what + ": " + value)
                           .toHtmlEscaped()
                           .toStdString();
    }
    notes[src] = {words.brief, help};
  }
  return notes;
}

}  // namespace

// A run's lines, samples and end come on the engine's thread; they are told on
// the flow's own. Posted events die with it.
class RunFlow::Observer : public engine::RunObserver {
 public:
  explicit Observer(RunFlow* flow) : flow_(flow) {}
  void Log(const std::string& line) override {
    QMetaObject::invokeMethod(
        flow_, [f = flow_, line] { f->views_.log.Append(line); },
        Qt::QueuedConnection);
  }
  void Sample(const engine::MetricsSample& sample) override {
    QMetaObject::invokeMethod(
        flow_, [f = flow_, sample] { f->Sampled(sample); },
        Qt::QueuedConnection);
  }
  void Finished(const engine::RunResult& result) override {
    QMetaObject::invokeMethod(
        flow_, [f = flow_, result] { f->Finished(result); },
        Qt::QueuedConnection);
  }

 private:
  RunFlow* flow_;
};

RunFlow::RunFlow(doc::Session& session, engine::Engine& engine,
                 qtui::Background& background, Views views,
                 std::function<bool()> engine_ready, std::function<bool()> busy)
    : session_(session),
      engine_(engine),
      background_(background),
      views_(views),
      engine_ready_(std::move(engine_ready)),
      busy_(std::move(busy)) {
  timer_.setSingleShot(true);
  connect(&timer_, &QTimer::timeout, this, [this] { Validate(); });
  long_timer_.setSingleShot(true);
  connect(&long_timer_, &QTimer::timeout, this, [this] {
    long_ = true;
    emit Changed();
  });
}

RunFlow::~RunFlow() { EndNow(); }

void RunFlow::Edited() {
  schedule_.Edited(os::Now());
  Schedule();
}

void RunFlow::ValidateNow() {
  schedule_.DueNow();
  Schedule();
}

void RunFlow::Cancel() {
  schedule_.Cancel();
  Schedule();
}

void RunFlow::Forget() {
  if (trend_.empty()) return;
  trend_.Clear();
  views_.canvas.ShowNotes({});
}

bool RunFlow::idle() const {
  return !schedule_.running() && !schedule_.DueIn(os::Now()).has_value() &&
         !run_;
}

void RunFlow::Schedule() {
  if (schedule_.cancel_wanted() && token_) token_->Cancel();
  const auto in = schedule_.DueIn(os::Now());
  if (in) {
    timer_.start(static_cast<int>(in->count()));
  } else {
    timer_.stop();
  }
  emit Changed();
}

void RunFlow::Validate() {
  if (busy_()) {
    timer_.start(kAfterBusyMs);
    return;
  }
  const int id = schedule_.Started();
  const auto done = [&](const std::optional<std::string>& text) {
    if (text) views_.validation.ShowText(*text);
    schedule_.Finished(id);
    emit Changed();
  };
  if (!engine_ready_() || run_) {  // nothing can play it now
    done(std::nullopt);
    return;
  }
  if (Empty(session_.graph())) {
    done("The canvas is empty");
    return;
  }
  auto started = session_.StartValidation();
  if (const auto* why = std::get_if<std::string>(&started)) {
    done(*why);
    return;
  }
  const auto job = std::make_shared<doc::ValidationJob>(
      std::get<doc::ValidationJob>(std::move(started)));
  auto token = std::make_shared<engine::CancelToken>();
  auto report = std::make_shared<engine::Report>();
  token_ = token;
  long_ = false;
  long_timer_.start(kLongMs);
  background_.Run(
      [this, job, token, report] {
        *report = doc::Play(engine_, *job, *token);
      },
      [this, id, job, token, report] {
        if (token_ == token) token_.reset();
        if (!token->cancelled()) {
          if (const auto kept = session_.FinishValidation(*job, *report)) {
            views_.validation.Show(*kept);
            views_.canvas.ShowLinkNotes(WordsOnLinks(session_));
            emit Validated();
            views_.panes.setCurrentWidget(&views_.validation);  // an answer
          }
        } else if (!schedule_.DueIn(os::Now())) {
          views_.validation.ShowText("Validation cancelled — press Validate");
        }
        schedule_.Finished(id);
        Schedule();
      });
  emit Changed();
}

std::optional<std::string> RunFlow::Run() {
  const auto plan = session_.PlayedPlan();
  if (const auto* why = std::get_if<std::string>(&plan)) return *why;
  views_.log.Clear();
  views_.panes.setCurrentWidget(&views_.log);
  trend_.Clear();
  owners_ = session_.Owners();
  views_.metrics.Clear();
  views_.canvas.ShowNotes({});
  engine::RunOptions options;
  options.measure = true;  // a run is watched
  run_.emplace(engine_.Run(std::get<model::Plan>(plan), {}, options,
                           std::make_shared<Observer>(this)));
  emit Changed();
  return std::nullopt;
}

void RunFlow::Stop() {
  if (run_) run_->Stop();
}

void RunFlow::EndNow() {
  run_.reset();  // stops the run and waits for it: its observer posts here
}

void RunFlow::Sampled(const engine::MetricsSample& sample) {
  trend_.Add(sample);
  views_.metrics.Show(trend_);
  views_.canvas.ShowNotes(trend_.Notes(owners_), doc::NotesHelp());
}

void RunFlow::Finished(const engine::RunResult& result) {
  views_.log.Finished(result);
  if (run_) {
    // Its end is here; letting it go still waits for the engine, off the GUI.
    auto ended =
        std::make_shared<std::optional<engine::RunHandle>>(std::move(run_));
    run_.reset();
    background_.Run([ended] { ended->reset(); }, [] {});
  }
  emit RunEnded();
  emit Changed();
}

}  // namespace gps::ui
