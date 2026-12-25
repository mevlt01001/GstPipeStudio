// local.h – the engine in this process: answers the registry's questions,
// validates, runs and imports pipelines.
// Secret: the run and validation loops: threads, how often they look at the
// bus, how many log lines they hold. gst_init must have been called.
// engine.supervisor puts this same engine in a child process.
// SPDX-License-Identifier: MIT
#ifndef GPS_ENGINE_LOCAL_LOCAL_H_
#define GPS_ENGINE_LOCAL_LOCAL_H_

#include <cstdint>
#include <memory>
#include <string>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "model/caps/caps.h"
#include "model/catalog/catalog.h"
#include "model/plan/plan.h"

namespace gps::engine {

class LocalEngine : public Engine {
 public:
  LocalEngine();  // its pipelines can use the pretend detector too
  model::VersionInfo Version() override;
  std::vector<model::FactoryEntry> Factories() override;
  std::variant<model::FactoryInfo, std::string> Factory(
      const std::string& name) override;
  std::variant<std::vector<std::string>, std::string> Compatible(
      const std::string& caps) override;
  std::variant<model::ParsedCaps, std::string> Caps(
      const std::string& text) override;
  std::variant<std::vector<model::FactoryEntry>, std::string> PluginFile(
      const std::string& path) override;  // in this process
  void Refresh()
      override;  // a plugin already loaded stays as it was: engine.supervisor
                 // sees its new file, this one cannot
  Report Validate(const model::Plan& plan, const ValidateOptions& options,
                  const CancelToken& cancel) override;
  RunHandle Run(const model::Plan& plan, const model::ParamValues& values,
                const RunOptions& options,
                std::shared_ptr<RunObserver> observer) override;
  std::variant<model::Imported, std::string> Import(
      const std::string& launch_text, std::int64_t probe_ms,
      const CancelToken& cancel) override;
};

}  // namespace gps::engine

#endif  // GPS_ENGINE_LOCAL_LOCAL_H_
