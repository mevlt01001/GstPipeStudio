// live.cc – see live.h.
// SPDX-License-Identifier: MIT
#include "ship/module/live.h"

#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include "engine/api/api.h"
#include "engine/verdict/verdict.h"
#include "gst/pipeline/pipeline.h"
#include "ship/manifest/manifest.h"
#include "ship/module/self.h"

namespace gps::ship {
namespace {

using End = engine::RunResult::End;

constexpr int kPollMs = 50;  // how long one look at the bus waits
constexpr std::chrono::milliseconds kReasonMs{
    1000};  // how long a refused start waits for the bus to tell why

std::int64_t NowNs() {
  return std::chrono::steady_clock::now().time_since_epoch() /
         std::chrono::nanoseconds(1);
}

}  // namespace

std::variant<std::shared_ptr<Live>, std::string> Live::make(const Self& self,
                                                            Log log) {
  gst::Options options;
  options.meter = true;
  for (const Port& p : self.manifest.ports) {
    options.host_ports.push_back({p.name, p.element, p.pad, p.is_src, p.caps});
  }
  auto created = gst::LivePipeline::create(self.plan, options);
  if (created.error) return created.error->message;
  if (auto problem = engine::ProblemOf(created.pipeline->snapshot(), false)) {
    return problem->message;
  }
  return std::shared_ptr<Live>(
      new Live(std::move(created.pipeline), std::move(log)));
}

Live::Live(std::unique_ptr<gst::LivePipeline> pipe, Log log)
    : pipe_(std::move(pipe)), log_(std::move(log)) {
  listener_ = std::thread([this] { listen(); });
}

Live::~Live() { stop(); }

std::optional<std::string> Live::change(bool (gst::LivePipeline::*to)(),
                                        const char* failed) {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (end_) {
      return "The pipeline has ended; stop it before starting it again.";
    }
  }
  std::int64_t never = 0;
  startedNs_.compare_exchange_strong(never, NowNs());
  if ((pipe_.get()->*to)()) return std::nullopt;
  std::unique_lock<std::mutex> lock(mutex_);
  changed_.wait_for(lock, kReasonMs, [this] { return end_ || stopped_; });
  return end_ && !end_->message.empty() ? end_->message : failed;
}

std::optional<std::string> Live::play() {
  return change(&gst::LivePipeline::play,
                "Failed to transition pipeline to PLAYING");
}
std::optional<std::string> Live::pause() {
  return change(&gst::LivePipeline::pause,
                "Failed to transition pipeline to PAUSED");
}

bool Live::SendEos() {
  if (!startedNs_) return false;
  if (!pipe_->SendEos()) {
    eosAsked_ = true;  // still starting: the listener asks again
  }
  return true;
}

std::optional<std::string> Live::wait(std::int64_t ms) {
  std::unique_lock<std::mutex> lock(mutex_);
  const auto over = [this] { return end_ || stopped_; };
  if (ms < 0) {
    changed_.wait(lock, over);
  } else if (!changed_.wait_for(lock, std::chrono::milliseconds(ms), over)) {
    return "Timed out waiting for EOS";
  }
  if (!end_) return "The pipeline was stopped.";
  if (end_->end == End::kEos) return std::nullopt;
  return end_->message;
}

void Live::stop() {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (stopped_) return;
    stopped_ = true;
  }
  changed_.notify_all();
  pipe_->stop();
  quit_ = true;
  listener_.join();
}

double Live::ElapsedMs() const {
  const std::int64_t started = startedNs_;
  return started ? (NowNs() - started) / 1e6 : 0;
}

// The same verdicts a run gets from engine.local.
void Live::listen() {
  while (!quit_) {
    if (eosAsked_ && pipe_->SendEos()) eosAsked_ = false;
    if (auto problem = engine::ProblemOf(pipe_->snapshot(), true)) {
      end(*problem);
    }
    const auto event = pipe_->PollBus(kPollMs);
    if (!event) continue;
    if (event->kind == gst::BusEvent::Kind::kWarning) log_(2, event->message);
    auto result = engine::EndOf(*event, pipe_->snapshot());
    if (result && result->end == End::kEos) {
      pipe_->CheckMissing();
      if (auto problem = engine::ProblemOf(pipe_->snapshot(), true)) {
        result = problem;
      }
    }
    if (result) end(*result);
  }
}

// On the listening thread only.
void Live::end(const engine::RunResult& result) {
  if (end_) return;
  if (result.end != End::kEos) {
    log_(3, result.message);  // first: who waits finds it said
  }
  {
    std::lock_guard<std::mutex> lock(mutex_);
    end_ = result;
  }
  changed_.notify_all();
}

}  // namespace gps::ship
