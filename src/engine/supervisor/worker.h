// worker.h – one gps-engine-worker child process; engine.supervisor's own part,
// not its face. Talked to over a socket on its stdin and stdout (wire), its
// stderr read as log lines. SIGTERM asks it to end what it does; SIGKILL
// follows when it does not. How a process is started and reaped is
// os.process's.
// SPDX-License-Identifier: MIT
#ifndef GPS_ENGINE_SUPERVISOR_WORKER_H_
#define GPS_ENGINE_SUPERVISOR_WORKER_H_

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include "engine/api/api.h"
#include "engine/policy/policy.h"
#include "os/process/process.h"
#include "wire/wire.h"

namespace gps::engine::supervised {

constexpr std::int64_t kPollSliceMs =
    20;  // how often a wait looks at stop and the clock
constexpr std::int64_t kKillAfterTermMs =
    policy::kStopForceKillMs +
    500;  // a worker ends itself by then; a hung one is killed
constexpr std::int64_t kWatchdogGraceMs =
    2000;  // a validation's watchdog: its limit and this
constexpr std::int64_t kQueryTimeoutMs =
    30000;  // the registry's questions, plugin files included

enum class Asked { kGoOn, kEnd, kCutOff };  // of a worker, while it works

struct Answer {
  std::optional<wire::Frame>
      frame;  // the result or error line; empty when the worker gave none
  std::string failure;   // why there is no frame
  bool stopped = false;  // SIGTERM was sent, or it said its last words: this
                         // worker is ending, never ask it again
};

class Worker {
 public:
  static std::variant<std::unique_ptr<Worker>, std::string> Start(
      const std::string& path, const os::Env& env);
  ~Worker();  // its input closed, then SIGTERM, then SIGKILL after
              // kKillAfterTermMs; always reaped
  Worker(const Worker&) = delete;
  Worker& operator=(const Worker&) = delete;

  bool Alive();
  // Sends the request and reads until its result or error line. Log lines and
  // stderr lines go to log, a run's samples to sample (both may be empty). At
  // kEnd, or when watchdog_ms (0 = none) passes, SIGTERM is sent and the answer
  // still waited for: kKillAfterTermMs since it last said something. At kCutOff
  // it is killed.
  Answer Ask(const wire::Request& request,
             const std::function<void(const std::string&)>& log,
             const std::function<Asked()>& asked, std::int64_t watchdog_ms,
             const std::function<void(const MetricsSample&)>& sample = {});

 private:
  Worker(std::unique_ptr<os::Process> process, int io, int err)
      : process_(std::move(process)), io_(io), err_(err) {}
  void Send(std::string& text);  // what it takes now; the rest stays
  void Kill();

  std::unique_ptr<os::Process> process_;
  int io_, err_;
  os::Lines out_, said_;  // its stdout, its stderr
};

}  // namespace gps::engine::supervised

#endif  // GPS_ENGINE_SUPERVISOR_WORKER_H_
