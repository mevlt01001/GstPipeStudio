// session.h – a plan built and played once: update() validates it with temporary ends on its free pads and reports
// every pad (gps-update), run() plays it to the end, with or without live telemetry (gps-run, gps-monitor).
#pragma once

#include <functional>
#include <map>
#include <string>

#include "graph.h"
#include "runtime.h"

namespace gps {

using LogFn = std::function<void(const std::string& line)>;

struct UpdateOptions {
    int timeoutMs = 10000;
    std::function<bool()> shouldStop;  // polled; true ends update() at once with status error (gps-update: SIGINT, SIGTERM)
};

struct RunOptions {
    int timeoutMs = 0;                  // 0 = no limit
    std::function<bool()> shouldStop;   // polled; true makes run() send EOS (gps-run: SIGINT, SIGTERM)
    std::function<void(const TelemetrySample&)> onTelemetry; // optional, emitted every 250 ms
};

UpdateResult update(const Graph& plan, const UpdateOptions& options, const LogFn& log);
RunResult run(const Graph& plan, const std::map<std::string, std::string>& params, const RunOptions& options, const LogFn& log);

}  // namespace gps
