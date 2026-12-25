// local.cc – see local.h. The numbers are engine.policy's.
// SPDX-License-Identifier: MIT
#include "engine/local/local.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "engine/metrics/metrics.h"
#include "engine/policy/policy.h"
#include "engine/silence/silence.h"
#include "engine/verdict/verdict.h"
#include "gst/parse/parse.h"
#include "gst/pipeline/pipeline.h"
#include "gst/pretend/pretend.h"
#include "gst/registry/registry.h"
#include "gst/standin/standin.h"
#include "gst/unseen/unseen.h"
#include "gst/value/caps.h"
#include "model/caps/caps.h"
#include "model/catalog/catalog.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "os/clock/clock.h"
#include "os/packages/packages.h"

namespace gps::engine {
namespace {

using End = RunResult::End;

constexpr int kBusPollMs = 50;  // how long one look at the bus waits
constexpr int kLateLooks = 50;  // messages read when the time is up
constexpr size_t kMaxQueuedLines =
    10000;  // log lines held for the observer; beyond that the oldest go

// Lines may come from GStreamer's streaming threads; the observer hears them on
// the run's thread only.
class LineQueue {
 public:
  void Push(const std::string& line) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (lines_.size() >= kMaxQueuedLines) {
      lines_.pop_front();
      ++dropped_;
    }
    lines_.push_back(line);
  }
  template <class Fn>
  void Drain(const Fn& log) {
    std::deque<std::string> lines;
    size_t dropped = 0;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      lines.swap(lines_);
      std::swap(dropped, dropped_);
    }
    if (dropped) log("(" + std::to_string(dropped) + " log lines dropped)");
    for (const std::string& l : lines) log(l);
  }
  void DrainTo(RunObserver& observer) {
    Drain([&](const std::string& l) { observer.Log(l); });
  }

 private:
  std::mutex mutex_;
  std::deque<std::string> lines_;
  size_t dropped_ = 0;
};

constexpr const char* kSilentStart =
    "it could not be started, and does not say why";

class LocalRun : public RunControl {
 public:
  LocalRun(model::Plan plan, model::ParamValues values, RunOptions options,
           std::shared_ptr<RunObserver> observer)
      : plan_(std::move(plan)),
        values_(std::move(values)),
        options_(options),
        observer_(std::move(observer)) {
    ended_ = std::async(std::launch::async, [this] { return Work(); });
  }
  LocalRun(const LocalRun&) = delete;
  LocalRun& operator=(const LocalRun&) = delete;
  ~LocalRun() override {
    Stop();
    Wait();
  }
  void Stop() override {
    if (stopRequested_.exchange(true)) cut_off_ = true;
  }
  bool WaitFor(std::int64_t ms) override {
    return ended_.wait_for(std::chrono::milliseconds(ms)) ==
           std::future_status::ready;
  }
  RunResult Wait() override { return ended_.get(); }

 private:
  bool GaveNothing(const std::string& element,
                   const std::vector<gst::PadState>& pads) const {
    return std::ranges::none_of(
               plan_.links,
               [&](const auto& l) { return l.sink.element == element; }) &&
           std::ranges::none_of(pads, [&](const gst::PadState& p) {
             return p.element == element && p.passed > 0;
           });
  }
  RunResult Work() {
    const os::Moment begin = os::Now();
    RunResult result = Execute(begin);
    result.ms = os::MsSince(begin);
    lines_.DrainTo(*observer_);
    observer_->Finished(result);
    return result;
  }

  RunResult Execute(os::Moment begin) {
    if (plan_.elements.empty()) {
      return {End::kRefused, policy::kNothingYet, "", 0};
    }
    if (auto e = model::Check(plan_)) return {End::kError, e->message, "", 0};
    if (auto e = model::CheckValues(plan_, values_)) {
      return {End::kError, e->message, "", 0};
    }
    gst::Options gopts;
    gopts.param_values = values_;
    gopts.meter = options_.measure;
    auto created = gst::LivePipeline::Create(
        plan_, gopts, [this](const std::string& l) { lines_.Push(l); });
    if (created.error) {
      return {End::kError, created.error->message, created.error->element, 0,
              created.error->absent};
    }
    gst::LivePipeline& pipe = *created.pipeline;
    if (auto problem = ProblemOf(pipe.snapshot(), false)) return *problem;

    RunResult result;
    os::Moment last_sample = begin;
    SilenceWatch watch(plan_);
    std::vector<model::FactoryEntry> factories;  // once something is silent
    Silence silence;
    auto sample = [&] {
      last_sample = os::Now();
      lines_.DrainTo(*observer_);
      MetricsSample now =
          metrics::SampleOf(pipe.ReadMeter(), os::MsSince(begin));
      if (const auto waited = watch.Waited(now)) {
        if (factories.empty()) factories = gst::Factories();
        now.silence = SilenceOf(plan_, pipe.pads(), factories, *waited);
      }
      silence = now.silence;
      observer_->Sample(now);
    };
    const bool refused = !pipe.Play();
    const os::Moment played = os::Now();
    std::optional<End>
        stopping;  // Interrupted or Timeout once EOS has been sent
    bool nothing_came = false;
    bool closed = false;  // the window it was shown in: a stop too
    os::Moment stop_since, arrived_at, said_at;
    std::uint64_t arrived = 0;
    for (;;) {
      lines_.DrainTo(*observer_);
      if (options_.measure &&
          os::MsSince(last_sample) >= metrics::kSampleEveryMs) {
        sample();
      }
      if (auto problem = ProblemOf(pipe.snapshot(), true)) {
        result = *problem;
        break;
      }
      if (!stopping) {
        std::optional<End> reason;
        if (stopRequested_ || closed) {
          reason = End::kInterrupted;
        } else if (options_.timeout_ms > 0 &&
                   os::MsSince(begin) > options_.timeout_ms) {
          reason = End::kTimeout;
        }
        if (reason &&
            !pipe.SendEos()) {  // nothing started yet: nothing to finish
          result.end = *reason;
          nothing_came = true;
          break;
        }
        if (reason) {
          stopping = reason;
          stop_since = arrived_at = said_at = os::Now();
          arrived = pipe.ending().arrived;
        }
      } else {
        const gst::Ending ending = pipe.ending();
        if (ending.arrived != arrived) arrived_at = os::Now();
        arrived = ending.arrived;
        if (cut_off_ || (closed && ending.writes.empty()) ||
            !policy::MayFinish(os::MsSince(stop_since), os::MsSince(arrived_at),
                               ending.sources_ended)) {
          result.end = *stopping;
          if (!ending.writes.empty()) {
            result.element = ending.writes;
            result.message =
                "cut off before its end: the file may not be complete";
          }
          break;
        }
        if (os::MsSince(said_at) >= policy::kFinishSayMs) {
          said_at = os::Now();
          observer_->Log("still finishing what it writes");
        }
      }
      const auto event = pipe.PollBus(kBusPollMs);
      // What the others say then is only that the screen is gone.
      closed = closed || (event && event->window_closed);
      if (closed && event && event->kind == gst::BusEvent::Kind::kError) {
        continue;
      }
      const auto end = event ? EndOf(*event, pipe.snapshot()) : std::nullopt;
      if (!end) {
        if (refused && os::MsSince(played) > policy::kSilentStartMs) {
          result = {End::kError, kSilentStart, pipe.Refusing(), 0};
          break;
        }
        continue;
      }
      result = *end;
      if (result.end == End::kEos && stopping) result.end = *stopping;
      break;
    }
    if (options_.measure) sample();  // what the last interval held
    if (result.end == End::kEos || result.end == End::kInterrupted ||
        result.end == End::kTimeout) {
      // It may have ended before the loop looked.
      pipe.CheckMissing(nothing_came);
      if (auto problem = ProblemOf(pipe.snapshot(), true)) {
        result = *problem;
        // Of a source that gave nothing this is what is to be said, however
        // short the run was.
        if (options_.measure && GaveNothing(result.element, pipe.pads())) {
          const auto ms = static_cast<std::int64_t>(os::MsSince(played));
          const Silence all =
              SilenceOf(plan_, pipe.pads(), gst::Factories(), ms);
          result.element = all.element;
          result.message = all.message;
        }
      }
    }
    if (result.message.empty() &&
        (result.end == End::kInterrupted || result.end == End::kTimeout)) {
      result.message = silence.message;
      result.element = silence.element;
    }
    result.ms = os::MsSince(begin);
    lines_.DrainTo(*observer_);
    observer_->Ending(result);
    pipe.Stop();
    return result;
  }

  model::Plan plan_;
  model::ParamValues values_;
  RunOptions options_;
  std::shared_ptr<RunObserver> observer_;
  std::atomic<bool> stopRequested_{false};
  std::atomic<bool> cut_off_{false};  // asked to stop a second time
  LineQueue lines_;
  std::shared_future<RunResult> ended_;
};

// ---- validation

PadReport ReportOf(const gst::PadState& p) {
  PadReport r;
  r.element = p.element;
  r.pad = p.pad;
  r.identity = p.identity;
  r.template_name = p.template_name;
  r.presence = p.presence;
  r.is_src = p.is_src;
  r.linked = p.linked;
  r.temporary_end = p.temporary_end;
  r.unknown_data = p.unknown_data;
  r.spare = p.spare;
  r.caps = p.caps;
  r.allowed = p.allowed;
  r.allowed_structures = p.allowed_structures;
  return r;
}

std::string RefusalText(const gst::LinkRefusal& r) {
  return model::SpokenName(r.src) + " -> " + model::DisplayName(r.sink) + ": " +
         r.reason;
}

Diagnostic At(const gst::Disagreement& d) {
  return {d.src.element, model::PadText(d.src), d.message, true,
          d.between,     d.before_caps};
}

void SetProblem(Report& r, Report::Status status, const std::string& message,
                const std::string& element = "") {
  r.status = status;
  r.message = message;
  r.error_element = element;
}

// Every element that is not installed, at its place in the plan.
void Mark(const model::Plan& plan, Report& r) {
  for (const model::Plan::Element& e : plan.elements) {
    for (const os::Absent& a : r.absent) {
      if (a.element == e.factory) {
        r.diagnostics.push_back({e.name, {}, os::Say({a}), true});
      }
    }
  }
}

const char* SettledText(policy::Settled s) {
  switch (s) {
    case policy::Settled::kPart:
      return "no element is a source: nothing to wait for";
    case policy::Settled::kUnknownDataGrace:
      return "no ASYNC_DONE expected: an end sees unknown data, the other ends "
             "are ready";
    case policy::Settled::kLiveCaps:
      return "live pipeline: all links and caps negotiated; waiting for live "
             "input";
    case policy::Settled::kLiveIdle:
      return "live pipeline: links ready, waiting for live input";
    case policy::Settled::kNo:
      break;
  }
  return "";
}

bool NothingCame(const std::vector<gst::PadState>& pads) {
  return std::ranges::all_of(
      pads, [](const gst::PadState& p) { return p.passed == 0; });
}

// One for each output that lacks a queue: it goes behind it.
void AskForQueues(const Silence& silence, Report& r) {
  for (const model::SrcPadKey& pad : silence.queues) {
    r.diagnostics.push_back(
        {pad.element, model::PadText(pad), silence.message, true, {"queue"}});
  }
}

// The loop: start, then look until the plan settled, failed, timed out or was
// cancelled.
void Settle(gst::LivePipeline& pipe, const model::Plan& plan,
            std::int64_t timeout_ms, const CancelToken& cancel,
            os::Moment begin, LineQueue& lines,
            const std::function<void(const std::string&)>& say, Report& r) {
  using Status = Report::Status;
  // An element that loads a model does it here.
  const bool refused = !pipe.Start();
  const os::Moment started = os::Now();
  const std::int64_t wait_ms =
      policy::WaitAfterStartMs(timeout_ms, os::MsSince(begin));
  const bool fanout = !policy::UnqueuedBranches(plan).empty();
  const std::optional<Silence> part =
      PartOf(plan, pipe.pads(), gst::Factories());
  std::optional<double> unknown_at;
  double progress_at = 0;
  int negotiated = 0;
  const auto silence = [&](double waited, bool ended = false) {
    return SilenceOf(plan, pipe.pads(), gst::Factories(),
                     static_cast<std::int64_t>(waited), ended);
  };
  for (bool settled = false; !settled;) {
    lines.Drain(say);
    if (cancel.cancelled()) {
      r.status = Status::kError;
      r.message =
          "stopped before the pipeline settled, because the tool was asked to "
          "stop";
      return;
    }
    const gst::Snapshot snap = pipe.snapshot();
    if (snap.failure) {
      SetProblem(r, Status::kError, snap.failure->message,
                 snap.failure->element);
      return;
    }
    if (!snap.missing_pads.empty()) {
      r.status = Status::kPadMissing;
      return;
    }
    const gst::Readiness ready = pipe.readiness();
    const double now = os::MsSince(started);
    if (ready.negotiated != negotiated) {
      negotiated = ready.negotiated;
      progress_at = now;
    }
    const policy::Settled why = policy::settled(
        {now, progress_at, pipe.IsLive(), unknown_at, ready.ends_have_caps,
         ready.all_linked_pads_have_caps, ready.all_planned_links_connected,
         !snap.refused_links.empty(), part.has_value(), fanout});
    // With one that would not start nothing is settled, whatever the rest says.
    if (why != policy::Settled::kNo && !refused) {
      if (say) say(SettledText(why));
      r.part = why == policy::Settled::kPart;
      if (r.part && !part->element.empty()) {
        SetProblem(r, Status::kError, part->message, part->element);
        AskForQueues(*part, r);
      } else if (r.part) {
        r.message = part->message;
      } else if (why == policy::Settled::kLiveIdle) {
        r.message = silence(now).message;
      }
      return;
    }
    if (!snap.refused_links.empty() &&
        now - progress_at > static_cast<double>(policy::kRefusedGraceMs)) {
      SetProblem(r, Status::kError, snap.refused_links.front().reason);
      return;
    }
    // Late, it still reads what the bus holds: an element that failed after a
    // long start said why.
    const bool late = now > static_cast<double>(wait_ms);
    auto event = pipe.PollBus(late ? 0 : kBusPollMs);
    // No event can also be a message that says nothing: look behind it.
    for (int i = 0; late && !event && i < kLateLooks; ++i) {
      event = pipe.PollBus(0);
    }
    if (!event && late) {
      const Silence silent = silence(static_cast<double>(wait_ms));
      SetProblem(r, Status::kTimeout, silent.message, silent.element);
      AskForQueues(silent, r);
      return;
    }
    if (!event) {
      if (refused && now > static_cast<double>(policy::kSilentStartMs)) {
        SetProblem(r, Status::kError, kSilentStart, pipe.Refusing());
        return;
      }
      continue;
    }
    switch (event->kind) {
      case gst::BusEvent::Kind::kAsyncDone:  // an end makes it ready too
      case gst::BusEvent::Kind::kEos:
        settled = !refused;
        if (settled && NothingCame(pipe.pads())) {
          r.message = silence(now, true).message;
        }
        break;
      case gst::BusEvent::Kind::kUnknownData:
        unknown_at = os::MsSince(started);
        break;
      case gst::BusEvent::Kind::kError:
        if (const auto& d = event->disagreement) {
          SetProblem(r, Status::kError, d->message);
          r.diagnostics.push_back(At(*d));
          return;
        }
        SetProblem(r, Status::kError, event->text, event->element);
        return;
      case gst::BusEvent::Kind::kWarning:
        break;
    }
  }
}

// What was found, made ready to be told.
void Conclude(const model::Plan& plan, os::Moment begin, Report& r) {
  if (!r.absent.empty()) {
    Mark(plan, r);
  } else if (r.status != Report::Status::kOk && !r.error_element.empty() &&
             std::ranges::none_of(r.diagnostics, [&r](const Diagnostic& d) {
               return d.message == r.message;  // told, and where
             })) {
    r.diagnostics.insert(r.diagnostics.begin(),
                         {r.error_element, {}, r.message, true});
  }
  r.complete = policy::Complete(r);
  r.ms = os::MsSince(begin);
}

}  // namespace

Report LocalEngine::Validate(const model::Plan& plan,
                             const ValidateOptions& options,
                             const CancelToken& cancel) {
  using Status = Report::Status;
  const os::Moment begin = os::Now();
  LineQueue lines;  // GStreamer's threads speak too; the caller hears every
                    // line on its own thread
  auto say = [&](const std::string& l) {
    if (options.log) options.log(l);
  };
  Report r;
  if (plan.elements.empty()) {
    r.message = policy::kNothingYet;
  } else if (auto e = model::Check(plan)) {
    SetProblem(r, Status::kError, e->message);
  } else {
    gst::Options gopts;
    gopts.free_pads = gst::FreePadMode::kTemporaryEnd;
    gopts.meter = true;  // to tell who was silent
    gst::Unseen unseen;  // checked, not watched; both outlive the pipeline
    gst::StandIns stand_ins;
    gopts.with_pipeline = [&](_GstElement* pipeline) {
      unseen.Watch(pipeline);
      stand_ins.Watch(pipeline);
    };
    auto created = gst::LivePipeline::Create(
        plan, gopts, [&](const std::string& l) { lines.Push(l); });
    if (created.error) {
      SetProblem(r, Status::kError, created.error->message,
                 created.error->element);
      r.absent = created.error->absent;
    } else {
      gst::LivePipeline& pipe = *created.pipeline;
      Settle(pipe, plan, options.timeout_ms, cancel, begin, lines, say, r);
      if (r.status == Status::kOk && !r.part) pipe.CheckMissing();
      // What fails when an output did not come fails for want of it.
      if ((r.status == Status::kOk || r.status == Status::kError) &&
          !pipe.snapshot().missing_pads.empty()) {
        r.status = Status::kPadMissing;
      }
      // A run would stop there before the first picture, so it is told before a
      // picture that did not come.
      const auto places = stand_ins.Problems();
      const bool first =
          r.status == Status::kOk || r.status == Status::kTimeout;
      if (first && !places.empty()) {
        SetProblem(r, Status::kError, places[0].message, places[0].element);
      }
      for (size_t i = first ? 1 : 0; i < places.size(); ++i) {
        r.diagnostics.push_back(
            {places[i].element, {}, places[i].message, true});
      }
      const gst::Snapshot snap = pipe.snapshot();
      r.missing = snap.missing_pads;
      for (const gst::LinkRefusal& f : snap.refused_links) {
        if (f.further_on) {  // told where it is, and once
          const Diagnostic d = At(*f.further_on);
          SetProblem(r, Status::kError, d.message);
          if (std::ranges::find(r.diagnostics, d.message,
                                &Diagnostic::message) == r.diagnostics.end()) {
            r.diagnostics.insert(r.diagnostics.begin(), d);
          }
          continue;
        }
        r.refused.push_back({f.src, f.sink, f.reason});
        r.diagnostics.push_back(
            f.at_sink
                ? Diagnostic{f.sink.element, f.sink.name, RefusalText(f), true}
                : Diagnostic{f.src.element, model::PadText(f.src),
                             RefusalText(f), true, f.between, f.before_caps});
      }
      for (const model::SrcPadKey& m : snap.missing_pads) {
        r.diagnostics.push_back(
            {m.element, model::PadText(m), model::DisplayName(m), false});
      }
      if (r.status == Status::kPadMissing) {
        r.message = MissingText(r.missing.front());
        r.error_element.clear();
      }
      for (const gst::PadState& p : pipe.pads()) {
        r.pads.push_back(ReportOf(p));  // before NULL: pads and caps go with it
      }
      Conclude(plan, begin, r);
      lines.Drain(say);
      if (options.found) options.found(r);
      pipe.Stop();
      lines.Drain(say);
      return r;
    }
  }
  lines.Drain(say);
  Conclude(plan, begin, r);
  return r;
}

LocalEngine::LocalEngine() { gst::AddPretendDetector(); }

model::VersionInfo LocalEngine::Version() { return gst::Version(); }
std::vector<model::FactoryEntry> LocalEngine::Factories() {
  return gst::Factories();
}
std::variant<model::FactoryInfo, std::string> LocalEngine::Factory(
    const std::string& name) {
  return gst::Factory(name);
}
std::variant<std::vector<std::string>, std::string> LocalEngine::Compatible(
    const std::string& caps) {
  return gst::Compatible(caps);
}
std::variant<model::ParsedCaps, std::string> LocalEngine::Caps(
    const std::string& text) {
  return gst::ParseCaps(text);
}
std::variant<std::vector<model::FactoryEntry>, std::string>
LocalEngine::PluginFile(const std::string& path) {
  return gst::PluginFile(path);
}
void LocalEngine::Refresh() { gst::Refresh(); }

RunHandle LocalEngine::Run(const model::Plan& plan,
                           const model::ParamValues& values,
                           const RunOptions& options,
                           std::shared_ptr<RunObserver> observer) {
  return RunHandle(
      std::make_unique<LocalRun>(plan, values, options, std::move(observer)));
}

std::variant<model::Imported, std::string> LocalEngine::Import(
    const std::string& launch_text, std::int64_t probe_ms,
    const CancelToken& cancel) {
  if (auto why = policy::CheckProbe(probe_ms)) return *why;
  auto imported = gst::ParseLaunch(launch_text, probe_ms,
                                   [&cancel] { return cancel.cancelled(); });
  if (cancel.cancelled()) return kCancelled;
  if (const auto* it = std::get_if<model::Imported>(&imported)) {
    if (auto e = model::Check(it->plan)) return e->message;
  }
  return imported;
}

}  // namespace gps::engine
