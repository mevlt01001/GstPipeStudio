// supervisor.h – the engine in child processes: what the engine does, where a
// crash or a hang cannot reach the caller. Secret (C6): worker process
// lifetimes, the isolated registry of a plugin file, framing, the SIGTERM ->
// SIGKILL escalation. Five lifetimes (docs/v3/module-guide.md §7,
// step2-isolation-validation.md §6):
//   - registry questions: one long-lived worker, one question at a time,
//   started again after a crash or Refresh();
//   - PluginFile: a fresh worker each time, with an empty temporary registry
//   and no plugin path;
//   - import: a fresh worker each time;
//   - validate: a worker each, one of them kept after a clean answer for the
//   next; cancelled, timed out, crashed or older than the last Refresh() ->
//   ended. Two at once (two tabs) do not disturb each other;
//   - run: a worker of its own per RunHandle.
// A crash, a hang or a cancel is no new status: an error with its own message.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_ENGINE_SUPERVISOR_SUPERVISOR_H_
#define GPS_V3_ENGINE_SUPERVISOR_SUPERVISOR_H_

#include <memory>
#include <string>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "model/caps/caps.h"
#include "model/catalog/catalog.h"
#include "model/plan/plan.h"

namespace gps::engine {

struct SupervisorOptions {
  std::string worker_path;  // the gps-engine-worker program; the gate finds it,
                            // this module never searches
  std::vector<std::string> plugin_dirs =
      {};  // absolute; searched for plugins before the inherited
           // GST_PLUGIN_PATH
};

class SupervisorEngine final : public Engine {
 public:
  explicit SupervisorEngine(SupervisorOptions options);
  ~SupervisorEngine()
      override;  // ends its idle workers; a RunHandle ends its own
  SupervisorEngine(const SupervisorEngine&) = delete;
  SupervisorEngine& operator=(const SupervisorEngine&) = delete;

  // Version() and Factories() are empty when no worker could answer.
  model::VersionInfo Version() override;
  std::vector<model::FactoryEntry> Factories() override;
  std::variant<model::FactoryInfo, std::string> Factory(
      const std::string& name) override;
  std::variant<std::vector<std::string>, std::string> Compatible(
      const std::string& caps) override;
  std::variant<model::ParsedCaps, std::string> Caps(
      const std::string& text) override;
  std::variant<std::vector<model::FactoryEntry>, std::string> PluginFile(
      const std::string& path) override;
  void Refresh() override;
  Report Validate(const model::Plan& plan, const ValidateOptions& options,
                  const CancelToken& cancel) override;
  RunHandle Run(const model::Plan& plan, const model::ParamValues& values,
                const RunOptions& options,
                std::shared_ptr<RunObserver> observer) override;
  std::variant<model::Imported, std::string> Import(
      const std::string& launch_text, std::int64_t probe_ms) override;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace gps::engine

#endif  // GPS_V3_ENGINE_SUPERVISOR_SUPERVISOR_H_
