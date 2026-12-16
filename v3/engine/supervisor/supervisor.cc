// supervisor.cc – see supervisor.h.
// SPDX-License-Identifier: MIT
#include "engine/supervisor/supervisor.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "engine/policy/policy.h"
#include "engine/supervisor/worker.h"
#include "model/caps/caps.h"
#include "model/catalog/catalog.h"
#include "model/plan/plan.h"
#include "os/files/files.h"
#include "os/process/process.h"
#include "wire/wire.h"

namespace gps::engine {
namespace {

using supervised::Answer;
using supervised::Worker;
using Clock = std::chrono::steady_clock;

double MsSince(Clock::time_point t) {
  return std::chrono::duration<double, std::chrono::milliseconds::period>(
             Clock::now() - t)
      .count();
}

template <class T>
std::variant<T, std::string> AnswerOf(const Answer& a) {
  if (!a.frame) return a.failure;
  if (a.frame->kind() == wire::Frame::Kind::kError) return a.frame->text();
  T out;
  a.frame->read(out);
  return out;
}

// One question to a worker that lives only for it.
template <class T>
std::variant<T, std::string> AskFresh(const std::string& worker_path,
                                      const os::Env& env,
                                      const wire::Request& q,
                                      std::int64_t watchdog_ms) {
  auto started = Worker::start(worker_path, env);
  if (auto* why = std::get_if<std::string>(&started)) return *why;
  return AnswerOf<T>(
      std::get<std::unique_ptr<Worker>>(started)->ask(q, {}, {}, watchdog_ms));
}

// Every worker's environment but PluginFile's: these plugin folders before the
// inherited ones. GStreamer does not look at GST_PLUGIN_PATH when
// GST_PLUGIN_PATH_1_0 is set, even to nothing.
os::Env searching(const std::vector<std::string>& plugin_dirs) {
  if (plugin_dirs.empty()) return {};
  const char* inherited = std::getenv("GST_PLUGIN_PATH_1_0");
  if (!inherited) inherited = std::getenv("GST_PLUGIN_PATH");
  std::string path;
  auto add = [&](const std::string& folder) {
    path += (path.empty() ? "" : ":") + folder;
  };
  for (const std::string& folder : plugin_dirs) add(folder);
  for (const std::string& folder : os::PathList(inherited ? inherited : "")) {
    add(folder);
  }
  return {{"GST_PLUGIN_PATH_1_0", path}};
}

wire::Request request(wire::Request::Op op, const std::string& text = "") {
  wire::Request q;
  q.op = op;
  q.text = text;
  return q;
}

Report failed(const std::string& why, Clock::time_point begin) {
  Report r;
  r.status = Report::Status::kError;
  r.message = why;
  r.ms = MsSince(begin);
  r.complete = policy::complete(r);
  return r;
}

// One run in a worker of its own, on a thread of its own: the observer hears it
// there.
class SupervisedRun : public RunControl {
 public:
  SupervisedRun(const std::string& worker_path, const os::Env& env,
                wire::Request q, std::int64_t watchdog_ms,
                std::shared_ptr<RunObserver> observer)
      : ended_(std::async(std::launch::async, [this, worker_path, env, q,
                                               watchdog_ms, observer] {
          RunResult result = play(worker_path, env, q, watchdog_ms, *observer);
          observer->finished(result);
          return result;
        })) {}
  SupervisedRun(const SupervisedRun&) = delete;
  SupervisedRun& operator=(const SupervisedRun&) = delete;
  ~SupervisedRun() override { wait(); }
  void stop() override { stop_ = true; }
  bool WaitFor(std::int64_t ms) override {
    return ended_.wait_for(std::chrono::milliseconds(ms)) ==
           std::future_status::ready;
  }
  RunResult wait() override { return ended_.get(); }

 private:
  RunResult play(const std::string& worker_path, const os::Env& env,
                 const wire::Request& q, std::int64_t watchdog_ms,
                 RunObserver& observer) {
    const Clock::time_point begin = Clock::now();
    RunResult r;
    auto started = Worker::start(worker_path, env);
    if (auto* why = std::get_if<std::string>(&started)) {
      r.message = *why;
      return r;
    }
    auto& worker = std::get<std::unique_ptr<Worker>>(started);
    const Answer a = worker->ask(
        q, [&](const std::string& l) { observer.log(l); },
        [this] { return stop_.load(); }, watchdog_ms,
        [&](const MetricsSample& s) { observer.sample(s); });
    if (a.frame && a.frame->kind() == wire::Frame::Kind::kResult &&
        a.frame->read(r)) {
      return r;
    }
    r.end = a.stopped ? RunResult::End::kInterrupted : RunResult::End::kError;
    r.message = a.frame ? a.frame->text() : a.failure;
    r.ms = MsSince(begin);
    return r;
  }

  std::atomic<bool> stop_{false};
  std::shared_future<RunResult>
      ended_;  // last: its thread starts once the members above are made
};

}  // namespace

struct SupervisorEngine::Impl {
  SupervisorOptions options;
  os::Env env;  // every worker's but PluginFile's
  std::mutex registry_mutex;
  std::unique_ptr<Worker> registry;
  std::mutex validate_mutex;
  std::unique_ptr<Worker> idle_validator;
  std::shared_ptr<std::atomic<bool>>
      validating;  // the running validation's "superseded" flag
  std::int64_t refreshed =
      0;  // how many times: a validator from before the last one is not kept

  template <class T>
  std::variant<T, std::string> query(const wire::Request& q) {
    std::lock_guard<std::mutex> lock(registry_mutex);
    if (!registry || !registry->alive()) {
      registry.reset();
      auto started = Worker::start(options.worker_path, env);
      if (auto* why = std::get_if<std::string>(&started)) return *why;
      registry = std::move(std::get<std::unique_ptr<Worker>>(started));
    }
    const Answer a = registry->ask(q, {}, {}, supervised::kQueryTimeoutMs);
    if (!a.frame || a.stopped) registry.reset();
    return AnswerOf<T>(a);
  }
};

SupervisorEngine::SupervisorEngine(SupervisorOptions options)
    : impl_(std::make_unique<Impl>()) {
  impl_->options = std::move(options);
  impl_->env = searching(impl_->options.plugin_dirs);
}
SupervisorEngine::~SupervisorEngine() = default;

model::VersionInfo SupervisorEngine::version() {
  auto r =
      impl_->query<model::VersionInfo>(request(wire::Request::Op::kVersion));
  return std::holds_alternative<model::VersionInfo>(r)
             ? std::get<model::VersionInfo>(r)
             : model::VersionInfo{};
}

std::vector<model::FactoryEntry> SupervisorEngine::factories() {
  auto r =
      impl_->query<wire::FactoryList>(request(wire::Request::Op::kFactories));
  return std::holds_alternative<wire::FactoryList>(r)
             ? std::get<wire::FactoryList>(r).elements
             : std::vector<model::FactoryEntry>{};
}

std::variant<model::FactoryInfo, std::string> SupervisorEngine::factory(
    const std::string& name) {
  return impl_->query<model::FactoryInfo>(
      request(wire::Request::Op::kFactory, name));
}

std::variant<std::vector<std::string>, std::string>
SupervisorEngine::compatible(const std::string& caps) {
  auto r = impl_->query<wire::CompatibleFactories>(
      request(wire::Request::Op::kCompatible, caps));
  if (auto* why = std::get_if<std::string>(&r)) return *why;
  return std::get<wire::CompatibleFactories>(r).factories;
}

std::variant<model::ParsedCaps, std::string> SupervisorEngine::caps(
    const std::string& text) {
  return impl_->query<model::ParsedCaps>(
      request(wire::Request::Op::kCaps, text));
}

std::variant<std::vector<model::FactoryEntry>, std::string>
SupervisorEngine::PluginFile(const std::string& path) {
  os::TempFolder folder("gps-plugin-file");  // made first, gone last: after the
                                             // worker that used it
  if (folder.path().empty()) {
    return std::string(
        "cannot make a temporary folder for the plugin's registry");
  }
  // Its own empty registry (the user's is not touched), no plugin path (an
  // installed copy cannot shadow the file), every symbol bound at load (a
  // missing one fails now, not when an element is made).
  const os::Env env{{"GST_REGISTRY_1_0", folder.path() + "/registry.bin"},
                    {"LD_BIND_NOW", "1"},
                    {"GST_PLUGIN_PATH_1_0", ""},
                    {"GST_PLUGIN_PATH", ""}};
  auto r =
      AskFresh<wire::FactoryList>(impl_->options.worker_path, env,
                                  request(wire::Request::Op::kPluginFile, path),
                                  supervised::kQueryTimeoutMs);
  if (auto* why = std::get_if<std::string>(&r)) return *why;
  return std::get<wire::FactoryList>(r).elements;
}

void SupervisorEngine::refresh() {
  std::unique_ptr<Worker> registry,
      validator;  // they end after the locks: that may take a while
  {
    std::lock_guard<std::mutex> lock(impl_->registry_mutex);
    registry = std::move(impl_->registry);
  }
  std::lock_guard<std::mutex> lock(impl_->validate_mutex);
  validator = std::move(impl_->idle_validator);
  ++impl_->refreshed;
}

Report SupervisorEngine::validate(const model::Plan& plan,
                                  const ValidateOptions& options,
                                  const CancelToken& cancel) {
  const Clock::time_point begin = Clock::now();
  auto superseded = std::make_shared<std::atomic<bool>>(false);
  std::unique_ptr<Worker> worker;
  std::int64_t refreshed = 0;
  {
    std::lock_guard<std::mutex> lock(impl_->validate_mutex);
    if (impl_->validating) {
      *impl_->validating =
          true;  // the one before ends now; its caller hears it was stopped
    }
    impl_->validating = superseded;
    worker = std::move(impl_->idle_validator);
    refreshed = impl_->refreshed;
  }
  if (worker && !worker->alive()) worker.reset();
  if (!worker) {
    auto started = Worker::start(impl_->options.worker_path, impl_->env);
    if (auto* why = std::get_if<std::string>(&started)) {
      return failed(*why, begin);
    }
    worker = std::move(std::get<std::unique_ptr<Worker>>(started));
  }
  wire::Request q = request(wire::Request::Op::kValidate);
  q.plan = plan;
  q.timeout_ms = options.timeout_ms > 0 ? options.timeout_ms
                                        : policy::kDefaultValidateTimeoutMs;
  const Answer a = worker->ask(
      q, options.log, [&] { return cancel.cancelled() || *superseded; },
      q.timeout_ms + supervised::kWatchdogGraceMs);
  std::lock_guard<std::mutex> lock(impl_->validate_mutex);
  if (impl_->validating == superseded) impl_->validating.reset();
  auto r = AnswerOf<Report>(a);
  if (auto* why = std::get_if<std::string>(&r)) return failed(*why, begin);
  const bool current = impl_->refreshed == refreshed;
  if (!a.stopped && current && !impl_->idle_validator) {
    impl_->idle_validator = std::move(worker);  // clean: kept for the next one
  }
  return std::get<Report>(r);
}

RunHandle SupervisorEngine::run(const model::Plan& plan,
                                const model::ParamValues& values,
                                const RunOptions& options,
                                std::shared_ptr<RunObserver> observer) {
  wire::Request q = request(wire::Request::Op::kRun);
  q.plan = plan;
  q.values = values;
  q.timeout_ms = options.timeout_ms;
  q.measure = options.measure;
  // A run with a timeout ends by itself; the watchdog catches a worker that
  // does not. A run without one is watched by its caller (stop).
  const std::int64_t watchdog_ms =
      options.timeout_ms > 0 ? options.timeout_ms + policy::kStopForceKillMs +
                                   supervised::kWatchdogGraceMs
                             : 0;
  return RunHandle(std::make_unique<SupervisedRun>(impl_->options.worker_path,
                                                   impl_->env, q, watchdog_ms,
                                                   std::move(observer)));
}

std::variant<model::Imported, std::string> SupervisorEngine::import(
    const std::string& launch_text, std::int64_t probe_ms) {
  if (auto why = policy::CheckProbe(probe_ms)) {
    return *why;  // before the watchdog counts on it
  }
  wire::Request q = request(wire::Request::Op::kImport, launch_text);
  q.timeout_ms = probe_ms;
  return AskFresh<model::Imported>(impl_->options.worker_path, impl_->env, q,
                                   probe_ms + supervised::kQueryTimeoutMs);
}

}  // namespace gps::engine
