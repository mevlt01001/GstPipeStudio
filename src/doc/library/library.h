// library.h – the factory catalog, asked once.
// Secret: what is kept (every answer of the catalog but a plugin file's) and
// when it is forgotten (Refresh). The GUI prefetches what it will ask, off its
// thread, so that its own questions are answered from here.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_LIBRARY_LIBRARY_H_
#define GPS_DOC_LIBRARY_LIBRARY_H_

#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "model/caps/caps.h"
#include "model/catalog/catalog.h"
#include "model/plan/plan.h"

namespace gps::doc {

// An engine whose catalog answers are kept; running is passed through. The
// session and the editor take it for the engine. Any thread may ask.
class Library : public engine::Engine {
 public:
  explicit Library(engine::Engine& engine) : engine_(engine) {}

  // The factories that are not kept yet; Prefetch asks them (it waits for the
  // engine: call it off the GUI thread).
  std::vector<std::string> Missing(
      const std::vector<std::string>& factories) const;
  void Prefetch(const std::vector<std::string>& factories);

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
  void Refresh() override;  // forgets everything, then the engine refreshes

  engine::Report Validate(const model::Plan& plan,
                          const engine::ValidateOptions& options,
                          const engine::CancelToken& cancel) override;
  engine::RunHandle Run(const model::Plan& plan,
                        const model::ParamValues& values,
                        const engine::RunOptions& options,
                        std::shared_ptr<engine::RunObserver> observer) override;
  std::variant<model::Imported, std::string> Import(
      const std::string& launch_text, std::int64_t probe_ms,
      const engine::CancelToken& cancel) override;

 private:
  engine::Engine& engine_;
  mutable std::mutex mutex_;  // the engine is asked without it
  std::optional<model::VersionInfo> version_;
  std::optional<std::vector<model::FactoryEntry>> factories_;
  std::map<std::string, std::variant<model::FactoryInfo, std::string>> factory_;
  std::map<std::string, std::variant<std::vector<std::string>, std::string>>
      compatible_;
  std::map<std::string, std::variant<model::ParsedCaps, std::string>> caps_;
};

}  // namespace gps::doc

#endif  // GPS_DOC_LIBRARY_LIBRARY_H_
