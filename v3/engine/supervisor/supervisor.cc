// supervisor.cc – see supervisor.h.
// SPDX-License-Identifier: MIT
#include "engine/supervisor/supervisor.h"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <future>
#include <mutex>

#include "engine/policy/policy.h"
#include "engine/supervisor/worker.h"
#include "os/files/files.h"
#include "os/process/process.h"
#include "wire/wire.h"

namespace gps::engine {
namespace {

using supervised::Answer;
using supervised::Worker;
using Clock = std::chrono::steady_clock;

double msSince(Clock::time_point t) {
  return std::chrono::duration<double, std::milli>(Clock::now() - t).count();
}

template <class T>
std::variant<T, std::string> answerOf(const Answer& a) {
  if (!a.frame) return a.failure;
  if (a.frame->kind() == wire::Frame::Kind::Error) return a.frame->text();
  T out;
  a.frame->read(out);
  return out;
}

// One question to a worker that lives only for it.
template <class T>
std::variant<T, std::string> askFresh(const std::string& workerPath,
                                      const os::Env& env,
                                      const wire::Request& q, long watchdogMs) {
  auto started = Worker::start(workerPath, env);
  if (auto* why = std::get_if<std::string>(&started)) return *why;
  return answerOf<T>(
      std::get<std::unique_ptr<Worker>>(started)->ask(q, {}, {}, watchdogMs));
}

// Every worker's environment but pluginFile's: these plugin folders before the
// inherited ones. GStreamer does not look at GST_PLUGIN_PATH when
// GST_PLUGIN_PATH_1_0 is set, even to nothing.
os::Env searching(const std::vector<std::string>& pluginDirs) {
  if (pluginDirs.empty()) return {};
  const char* inherited = std::getenv("GST_PLUGIN_PATH_1_0");
  if (!inherited) inherited = std::getenv("GST_PLUGIN_PATH");
  std::string path;
  auto add = [&](const std::string& folder) {
    path += (path.empty() ? "" : ":") + folder;
  };
  for (const std::string& folder : pluginDirs) add(folder);
  for (const std::string& folder : os::pathList(inherited ? inherited : ""))
    add(folder);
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
  r.status = Report::Status::Error;
  r.message = why;
  r.ms = msSince(begin);
  r.complete = policy::complete(r);
  return r;
}

// One run in a worker of its own, on a thread of its own: the observer hears it
// there.
class SupervisedRun : public RunControl {
 public:
  SupervisedRun(const std::string& workerPath, const os::Env& env,
                wire::Request q, long watchdogMs,
                std::shared_ptr<RunObserver> observer)
      : ended_(std::async(std::launch::async, [this, workerPath, env, q,
                                               watchdogMs, observer] {
          RunResult result = play(workerPath, env, q, watchdogMs, *observer);
          observer->finished(result);
          return result;
        })) {}
  ~SupervisedRun() override { wait(); }
  void stop() override { stop_ = true; }
  bool waitFor(long ms) override {
    return ended_.wait_for(std::chrono::milliseconds(ms)) ==
           std::future_status::ready;
  }
  RunResult wait() override { return ended_.get(); }

 private:
  RunResult play(const std::string& workerPath, const os::Env& env,
                 const wire::Request& q, long watchdogMs,
                 RunObserver& observer) {
    const Clock::time_point begin = Clock::now();
    RunResult r;
    auto started = Worker::start(workerPath, env);
    if (auto* why = std::get_if<std::string>(&started)) {
      r.message = *why;
      return r;
    }
    auto& worker = std::get<std::unique_ptr<Worker>>(started);
    const Answer a = worker->ask(
        q, [&](const std::string& l) { observer.log(l); },
        [this] { return stop_.load(); }, watchdogMs,
        [&](const MetricsSample& s) { observer.sample(s); });
    if (a.frame && a.frame->kind() == wire::Frame::Kind::Result &&
        a.frame->read(r))
      return r;
    r.end = a.stopped ? RunResult::End::Interrupted : RunResult::End::Error;
    r.message = a.frame ? a.frame->text() : a.failure;
    r.ms = msSince(begin);
    return r;
  }

  std::atomic<bool> stop_{false};
  std::shared_future<RunResult>
      ended_;  // last: its thread starts once the members above are made
};

}  // namespace

struct SupervisorEngine::Impl {
  SupervisorOptions options;
  os::Env env;  // every worker's but pluginFile's
  std::mutex registryMutex;
  std::unique_ptr<Worker> registry;
  std::mutex validateMutex;
  std::unique_ptr<Worker> idleValidator;
  std::shared_ptr<std::atomic<bool>>
      validating;  // the running validation's "superseded" flag
  long refreshed =
      0;  // how many times: a validator from before the last one is not kept

  template <class T>
  std::variant<T, std::string> query(const wire::Request& q) {
    std::lock_guard<std::mutex> lock(registryMutex);
    if (!registry || !registry->alive()) {
      registry.reset();
      auto started = Worker::start(options.workerPath, env);
      if (auto* why = std::get_if<std::string>(&started)) return *why;
      registry = std::move(std::get<std::unique_ptr<Worker>>(started));
    }
    const Answer a = registry->ask(q, {}, {}, supervised::kQueryTimeoutMs);
    if (!a.frame || a.stopped) registry.reset();
    return answerOf<T>(a);
  }
};

SupervisorEngine::SupervisorEngine(SupervisorOptions options)
    : impl_(std::make_unique<Impl>()) {
  impl_->options = std::move(options);
  impl_->env = searching(impl_->options.pluginDirs);
}
SupervisorEngine::~SupervisorEngine() = default;

model::VersionInfo SupervisorEngine::version() {
  auto r =
      impl_->query<model::VersionInfo>(request(wire::Request::Op::Version));
  return std::holds_alternative<model::VersionInfo>(r)
             ? std::get<model::VersionInfo>(r)
             : model::VersionInfo{};
}

std::vector<model::FactoryEntry> SupervisorEngine::factories() {
  auto r =
      impl_->query<wire::FactoryList>(request(wire::Request::Op::Factories));
  return std::holds_alternative<wire::FactoryList>(r)
             ? std::get<wire::FactoryList>(r).elements
             : std::vector<model::FactoryEntry>{};
}

std::variant<model::FactoryInfo, std::string> SupervisorEngine::factory(
    const std::string& name) {
  return impl_->query<model::FactoryInfo>(
      request(wire::Request::Op::Factory, name));
}

std::variant<std::vector<std::string>, std::string>
SupervisorEngine::compatible(const std::string& caps) {
  auto r = impl_->query<wire::CompatibleFactories>(
      request(wire::Request::Op::Compatible, caps));
  if (auto* why = std::get_if<std::string>(&r)) return *why;
  return std::get<wire::CompatibleFactories>(r).factories;
}

std::variant<model::ParsedCaps, std::string> SupervisorEngine::caps(
    const std::string& text) {
  return impl_->query<model::ParsedCaps>(
      request(wire::Request::Op::Caps, text));
}

std::variant<std::vector<model::FactoryEntry>, std::string>
SupervisorEngine::pluginFile(const std::string& path) {
  os::TempFolder folder("gps-plugin-file");  // made first, gone last: after the
                                             // worker that used it
  if (folder.path().empty())
    return std::string(
        "cannot make a temporary folder for the plugin's registry");
  // Its own empty registry (the user's is not touched), no plugin path (an
  // installed copy cannot shadow the file), every symbol bound at load (a
  // missing one fails now, not when an element is made).
  const os::Env env{{"GST_REGISTRY_1_0", folder.path() + "/registry.bin"},
                    {"LD_BIND_NOW", "1"},
                    {"GST_PLUGIN_PATH_1_0", ""},
                    {"GST_PLUGIN_PATH", ""}};
  auto r =
      askFresh<wire::FactoryList>(impl_->options.workerPath, env,
                                  request(wire::Request::Op::PluginFile, path),
                                  supervised::kQueryTimeoutMs);
  if (auto* why = std::get_if<std::string>(&r)) return *why;
  return std::get<wire::FactoryList>(r).elements;
}

void SupervisorEngine::refresh() {
  std::unique_ptr<Worker> registry,
      validator;  // they end after the locks: that may take a while
  {
    std::lock_guard<std::mutex> lock(impl_->registryMutex);
    registry = std::move(impl_->registry);
  }
  std::lock_guard<std::mutex> lock(impl_->validateMutex);
  validator = std::move(impl_->idleValidator);
  ++impl_->refreshed;
}

Report SupervisorEngine::validate(const model::Plan& plan,
                                  const ValidateOptions& options,
                                  const CancelToken& cancel) {
  const Clock::time_point begin = Clock::now();
  auto superseded = std::make_shared<std::atomic<bool>>(false);
  std::unique_ptr<Worker> worker;
  long refreshed = 0;
  {
    std::lock_guard<std::mutex> lock(impl_->validateMutex);
    if (impl_->validating)
      *impl_->validating =
          true;  // the one before ends now; its caller hears it was stopped
    impl_->validating = superseded;
    worker = std::move(impl_->idleValidator);
    refreshed = impl_->refreshed;
  }
  if (worker && !worker->alive()) worker.reset();
  if (!worker) {
    auto started = Worker::start(impl_->options.workerPath, impl_->env);
    if (auto* why = std::get_if<std::string>(&started))
      return failed(*why, begin);
    worker = std::move(std::get<std::unique_ptr<Worker>>(started));
  }
  wire::Request q = request(wire::Request::Op::Validate);
  q.plan = plan;
  q.timeoutMs = options.timeoutMs > 0 ? options.timeoutMs
                                      : policy::kDefaultValidateTimeoutMs;
  const Answer a = worker->ask(
      q, options.log, [&] { return cancel.cancelled() || *superseded; },
      q.timeoutMs + supervised::kWatchdogGraceMs);
  std::lock_guard<std::mutex> lock(impl_->validateMutex);
  if (impl_->validating == superseded) impl_->validating.reset();
  auto r = answerOf<Report>(a);
  if (auto* why = std::get_if<std::string>(&r)) return failed(*why, begin);
  const bool current = impl_->refreshed == refreshed;
  if (!a.stopped && current && !impl_->idleValidator)
    impl_->idleValidator = std::move(worker);  // clean: kept for the next one
  return std::get<Report>(r);
}

RunHandle SupervisorEngine::run(const model::Plan& plan,
                                const model::ParamValues& values,
                                const RunOptions& options,
                                std::shared_ptr<RunObserver> observer) {
  wire::Request q = request(wire::Request::Op::Run);
  q.plan = plan;
  q.values = values;
  q.timeoutMs = options.timeoutMs;
  q.measure = options.measure;
  // A run with a timeout ends by itself; the watchdog catches a worker that
  // does not. A run without one is watched by its caller (stop).
  const long watchdogMs = options.timeoutMs > 0
                              ? options.timeoutMs + policy::kStopForceKillMs +
                                    supervised::kWatchdogGraceMs
                              : 0;
  return RunHandle(std::make_unique<SupervisedRun>(impl_->options.workerPath,
                                                   impl_->env, q, watchdogMs,
                                                   std::move(observer)));
}

std::variant<model::Imported, std::string> SupervisorEngine::import(
    const std::string& launchText, long probeMs) {
  if (auto why = policy::checkProbe(probeMs))
    return *why;  // before the watchdog counts on it
  wire::Request q = request(wire::Request::Op::Import, launchText);
  q.timeoutMs = probeMs;
  return askFresh<model::Imported>(impl_->options.workerPath, impl_->env, q,
                                   probeMs + supervised::kQueryTimeoutMs);
}

}  // namespace gps::engine
