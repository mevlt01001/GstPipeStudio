// worker.h – one gps-engine-worker child process; engine.supervisor's own part, not its face.
// Started with fork + execve (the environment is built before the fork), talked to over a socket on its stdin and
// stdout (wire), its stderr read as log lines. SIGTERM asks it to end what it does; SIGKILL follows when it does not.
#pragma once

#include <sys/types.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "engine/policy/policy.h"
#include "wire/wire.h"

namespace gps::engine::supervised {

constexpr long kPollSliceMs = 20;                                    // how often a wait looks at stop and the clock
constexpr long kKillAfterTermMs = policy::kStopForceKillMs + 500;   // a worker ends itself by then; a hung one is killed
constexpr long kWatchdogGraceMs = 2000;                              // a validation's watchdog: its timeout and this
constexpr long kQueryTimeoutMs = 30000;                              // the registry's questions, plugin files included; an import besides its probe

using Env = std::vector<std::pair<std::string, std::string>>;  // variables set over the inherited environment

struct Answer {
    std::optional<wire::Frame> frame;  // the result or error line; empty when the worker gave none
    std::string failure;               // why there is no frame
    bool stopped = false;              // SIGTERM was sent: this worker is ending, never ask it again
};

class Worker {
public:
    static std::variant<std::unique_ptr<Worker>, std::string> start(const std::string& path, const Env& env);
    ~Worker();  // its input closed, then SIGTERM, then SIGKILL after kKillAfterTermMs; always reaped
    Worker(const Worker&) = delete;
    Worker& operator=(const Worker&) = delete;

    bool alive();
    // Sends the request and reads until its result or error line. Log lines and stderr lines go to log, a run's
    // samples to sample (both may be empty). When stop() turns true or watchdogMs (0 = none) passes, SIGTERM is sent and the answer still waited
    // for, kKillAfterTermMs at most.
    Answer ask(const wire::Request& request, const std::function<void(const std::string&)>& log,
               const std::function<bool()>& stop, long watchdogMs,
               const std::function<void(const MetricsSample&)>& sample = {});

private:
    Worker(pid_t pid, int io, int err) : pid_(pid), io_(io), err_(err) {}
    bool send(const std::string& text);
    bool waitExit(long ms);  // reaps; true when it has ended
    std::string deathText();

    pid_t pid_;
    int io_, err_;
    int status_ = 0;
    bool reaped_ = false;
    std::string out_, errText_;  // bytes read but not yet a whole line
};

}  // namespace gps::engine::supervised
