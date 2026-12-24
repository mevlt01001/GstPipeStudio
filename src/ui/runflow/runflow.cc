// runflow.cc – see runflow.h.
// SPDX-License-Identifier: MIT
#include "ui/runflow/runflow.h"

#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <QElapsedTimer>
#include <QMetaObject>
#include <QObject>
#include <QString>
#include <Qt>

#include "doc/pace/pace.h"
#include "doc/problems/problems.h"
#include "doc/remedy/remedy.h"
#include "doc/session/session.h"
#include "doc/standing/standing.h"
#include "doc/trend/trend.h"
#include "doc/view/view.h"
#include "engine/api/api.h"
#include "engine/explain/explain.h"
#include "model/capswords/capswords.h"
#include "model/catalog/catalog.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "os/clock/clock.h"
#include "qtui/background.h"
#include "ui/boxart/boxart.h"
#include "ui/canvas/canvas.h"
#include "ui/drawing/drawing.h"
#include "ui/panes/livepane.h"
#include "ui/panes/logpane.h"
#include "ui/panes/problemspane.h"

namespace gps::ui {
namespace {

constexpr int kAfterBusyMs = 50;  // a due check looks again
constexpr int kSlowMs = 3000;     // a check that takes this says why
constexpr double kReadMs = 900;   // between numbers that are shown
constexpr int kTickMs = 1000;     // how long it has played, told again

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
  // A refused one asks for something else than what came.
  for (const model::SrcPadKey& src : doc::RefusedOf(session)) {
    const auto& links = session.graph().links();
    const auto link = std::ranges::find(links, src, &model::Graph::Link::src);
    LinkNote& note = notes[src];
    note.refused = true;
    if (link == links.end() || link->caps.empty()) continue;
    note.lines = model::WordsOf(link->caps).brief;
    note.lines.insert(note.lines.begin(), "asks for");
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
  connect(&timer_, &QTimer::timeout, this, [this] { Check(); });
  slow_timer_.setSingleShot(true);
  connect(&slow_timer_, &QTimer::timeout, this, [this] {
    slow_ = true;
    emit Changed();
  });
  connect(&tick_, &QTimer::timeout, this, [this] { emit Ticked(); });
}

RunFlow::~RunFlow() { EndNow(); }

void RunFlow::Edited() {
  asked_ = false;
  schedule_.Edited(os::Now());
  Schedule();
}

void RunFlow::Hold(bool held) {
  schedule_.Hold(held);
  if (held) {
    ShowProblems({},
                 "New on this computer. A check starts its elements: cameras, "
                 "connections, files. Look it over, then press Check.");
  }
}

void RunFlow::CheckNow(bool look) {
  schedule_.DueNow();
  Begin(look);
}

void RunFlow::Ask() {
  schedule_.Asked();
  Begin(true);
}

void RunFlow::Begin(bool look) {
  asked_ = look;
  fresh_ = true;
  ended_.reset();  // a run's problem is not this check's
  Schedule();
}

void RunFlow::Cancel() {
  schedule_.Cancel();
  Schedule();
}

void RunFlow::Forget() {
  ended_.reset();
  explainer_.reset();
  Tell(std::nullopt);
  trend_.Clear();
  shown_ms_.reset();
  views_.live.Clear();
  views_.canvas.ShowPaces({});
}

void RunFlow::Tell(const std::optional<engine::Explanation>& explanation) {
  if (explanation == explanation_) return;
  explanation_ = explanation;
  const auto help = Help();
  views_.live.Explain(explanation,
                      help ? doc::WordOf(*help) + " and Run Again" : "");
  MarkBoxes();
}

std::optional<doc::Remedy> RunFlow::Help() const {
  auto help = explanation_ ? doc::RemedyOf(*explanation_) : std::nullopt;
  if (help && !doc::Fits(*help, session_.graph())) help.reset();
  return help;
}

void RunFlow::MarkBoxes() {
  Marks marks;
  const std::map<std::string, std::string> owners = session_.Owners();
  const auto mark = [&](const std::string& element, Mark as) {
    if (element.empty()) return;
    const auto owner = owners.find(element);
    marks[owner == owners.end() ? element : owner->second] = as;
  };
  if (explanation_ && explanation_->kind != engine::Explanation::Kind::kFine) {
    mark(explanation_->element, Mark::kSlowest);
  }
  for (const doc::Problem& problem : problems_) {
    if (problem.is_error) mark(problem.element, Mark::kProblem);
  }
  views_.canvas.ShowMarks(marks);
}

void RunFlow::Fill(doc::Facts& facts) const {
  facts.problems = problems_;
  facts.held = held();
  facts.slow_start = slow_ && validating();
  facts.stopping = stopping_;
  facts.running_ms = running() ? static_cast<double>(playing_.elapsed()) : 0;
  facts.ended = ended_;
}

void RunFlow::ShowProblems(std::vector<doc::Problem> problems,
                           const std::string& otherwise) {
  problems_ = std::move(problems);
  for (doc::Problem& p : problems_) {
    if (p.remedy && !doc::Fits(*p.remedy, session_.graph())) p.remedy.reset();
  }
  views_.problems.Show(problems_, otherwise);
  MarkBoxes();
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

void RunFlow::Check() {
  if (busy_()) {
    timer_.start(kAfterBusyMs);
    return;
  }
  if (run_) return;  // it stays due: Finished comes back to it
  const int id = schedule_.Started();
  const auto done = [&](const std::optional<std::string>& text) {
    if (text) ShowProblems({}, *text);
    schedule_.Finished(id);
    emit Changed();
  };
  if (!engine_ready_()) {  // nothing can play it now
    done(std::nullopt);
    return;
  }
  if (Empty(session_.graph())) {
    done("Nothing here yet: add an element to begin.");
    return;
  }
  auto started = session_.StartValidation(fresh_);
  if (const auto* why = std::get_if<std::string>(&started)) {
    ShowProblems({{"", *why, ""}}, "");
    done(std::nullopt);
    emit Checked(std::exchange(asked_, false), true);
    return;
  }
  const auto job = std::make_shared<doc::ValidationJob>(
      std::get<doc::ValidationJob>(std::move(started)));
  auto token = std::make_shared<engine::CancelToken>();
  auto report = std::make_shared<engine::Report>();
  token_ = token;
  slow_ = false;
  slow_timer_.start(kSlowMs);
  background_.Run(
      [this, job, token, report] {
        *report = doc::Play(engine_, *job, *token);
      },
      [this, id, job, token, report] {
        if (token_ == token) token_.reset();
        schedule_.Finished(id);
        if (!token->cancelled()) {
          schedule_.Took(report->ms);
          if (const auto kept = session_.FinishValidation(*job, *report)) {
            fresh_ = false;
            ShowProblems(doc::ProblemsOf(*kept),
                         "No problems: every link agrees on a format.");
            views_.canvas.ShowWords(WordsOnLinks(session_));
            emit Checked(std::exchange(asked_, false), !problems_.empty());
          }
        } else if (!schedule_.DueIn(os::Now())) {
          ShowProblems({},
                       "The check was stopped. Press Check to do it again.");
        }
        Schedule();
      });
  emit Changed();
}

std::optional<std::string> RunFlow::Run() {
  const auto plan = session_.PlayedPlan();
  if (const auto* why = std::get_if<std::string>(&plan)) return *why;
  views_.log.Clear();
  Forget();
  owners_ = session_.Owners();
  for (const auto& e : std::get<model::Plan>(plan).elements) {
    const auto asked = engine_.Factory(e.factory);  // known: it was shown
    const auto* info = std::get_if<model::FactoryInfo>(&asked);
    if (info && info->entry.is_source) {
      trend_.Without(e.name, doc::Metric::kInputRate);
    } else if (info && info->entry.is_sink) {
      trend_.Without(e.name, doc::Metric::kOutputRate);
    }
  }
  engine::RunOptions options;
  options.measure = true;  // a run is watched
  explainer_.emplace(std::get<model::Plan>(plan));
  run_.emplace(engine_.Run(std::get<model::Plan>(plan), {}, options,
                           std::make_shared<Observer>(this)));
  stopping_ = false;
  playing_.start();
  tick_.start(kTickMs);
  emit RunBegan();
  emit Changed();
  return std::nullopt;
}

void RunFlow::Stop() {
  if (!run_) return;
  run_->Stop();
  stopping_ = true;
  emit Changed();
}

void RunFlow::EndNow() {
  if (token_) token_->Cancel();  // the check: its thread is waited for
  tick_.stop();
  run_.reset();  // stops the run and waits for it: its observer posts here
}

void RunFlow::Sampled(const engine::MetricsSample& sample) {
  trend_.Add(sample);
  if (explainer_) explainer_->Add(sample);
  // Numbers that change more often cannot be read.
  if (shown_ms_ && sample.elapsed_ms - *shown_ms_ < kReadMs) return;
  shown_ms_ = sample.elapsed_ms;
  ShowNumbers();
}

void RunFlow::ShowNumbers() {
  views_.live.Show(trend_);
  views_.canvas.ShowPaces(doc::PacesOf(trend_, owners_));
  if (explainer_) Tell(explainer_->Now());  // else: another document now
}

void RunFlow::Finished(const engine::RunResult& result) {
  if (!trend_.empty()) ShowNumbers();  // the last there are
  views_.log.Finished(result);
  tick_.stop();
  ended_ = result;
  const auto problem = doc::ProblemOf(result);
  if (problem) ShowProblems({*problem}, "");
  if (run_) {
    // Its end is here; letting it go still waits for the engine, off the GUI.
    auto ended =
        std::make_shared<std::optional<engine::RunHandle>>(std::move(run_));
    run_.reset();
    background_.Run([ended] { ended->reset(); }, [] {});
  }
  emit RunEnded();
  if (problem) {
    schedule_.Cancel();        // what a check finds would go over this
    emit Checked(true, true);  // the run was asked for
  }
  Schedule();
}

}  // namespace gps::ui
