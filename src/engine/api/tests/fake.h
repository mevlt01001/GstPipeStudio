// fake.h – an engine for tests of what asks one: it knows the factories it is
// given and answers what it is told to.
// SPDX-License-Identifier: MIT
#ifndef GPS_ENGINE_API_TESTS_FAKE_H_
#define GPS_ENGINE_API_TESTS_FAKE_H_

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "model/caps/caps.h"
#include "model/catalog/catalog.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"

namespace gps::testing {

struct FakeEngine : engine::Engine {
  std::map<std::string, model::FactoryInfo> known;
  std::function<engine::Report(const model::Plan&, const engine::CancelToken&)>
      on_validate;
  std::function<engine::RunHandle(const model::Plan&, const engine::RunOptions&,
                                  std::shared_ptr<engine::RunObserver>)>
      on_run;
  std::function<std::variant<model::Imported, std::string>(const std::string&)>
      on_import;
  std::atomic<bool> import_hangs{false};  // until it is cancelled
  std::vector<std::string> compatible;    // of any caps

  // pads: "sink|<src_%u?"; '<' a src pad, '?' at the end Request, '~'
  // Sometimes, else Always. properties: "-name" read-only.
  void Knows(const std::string& factory, const std::string& pads,
             const std::vector<std::string>& properties = {}) {
    model::FactoryInfo info;
    info.entry.factory = factory;
    info.entry.is_source = true;
    for (size_t at = 0; at < pads.size();) {
      const size_t bar = std::min(pads.find('|', at), pads.size());
      model::PadTemplateInfo t;
      t.name = pads.substr(at, bar - at);
      if (t.name.back() == '?') t.presence = model::PadPresence::kRequest;
      if (t.name.back() == '~') t.presence = model::PadPresence::kSometimes;
      if (t.presence != model::PadPresence::kAlways) t.name.pop_back();
      t.is_src = t.name[0] == '<';
      if (t.is_src) {
        t.name.erase(0, 1);
      } else {
        info.entry.is_source = false;
      }
      info.pad_templates.push_back(t);
      at = bar + 1;
    }
    for (const std::string& p : properties) {
      model::PropertyInfo property;
      property.writable = p[0] != '-';
      property.name = property.writable ? p : p.substr(1);
      info.properties.push_back(property);
    }
    known[factory] = info;
  }

  std::variant<model::FactoryInfo, std::string> Factory(
      const std::string& name) override {
    const auto it = known.find(name);
    if (it == known.end()) return "factory " + name + " was not found";
    return it->second;
  }
  engine::Report Validate(const model::Plan& plan,
                          const engine::ValidateOptions&,
                          const engine::CancelToken& cancel) override {
    return on_validate ? on_validate(plan, cancel) : engine::Report{};
  }

  std::vector<model::FactoryEntry> Factories() override {
    std::vector<model::FactoryEntry> out;
    for (const auto& [name, info] : known) out.push_back(info.entry);
    return out;
  }
  engine::RunHandle Run(
      const model::Plan& plan, const model::ParamValues&,
      const engine::RunOptions& options,
      std::shared_ptr<engine::RunObserver> observer) override {
    return on_run ? on_run(plan, options, std::move(observer))
                  : engine::RunHandle(nullptr);
  }
  std::variant<model::Imported, std::string> Import(
      const std::string& text, std::int64_t,
      const engine::CancelToken& cancel) override {
    while (import_hangs) {
      if (cancel.cancelled()) return engine::kCancelled;
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return on_import ? on_import(text) : "fake";
  }

  // Not asked by any of them.
  model::VersionInfo Version() override { return {}; }
  std::variant<std::vector<std::string>, std::string> Compatible(
      const std::string&) override {
    if (!compatible.empty()) return compatible;
    return std::string("fake");
  }
  std::variant<model::ParsedCaps, std::string> Caps(
      const std::string&) override {
    return std::string("fake");
  }
  std::variant<std::vector<model::FactoryEntry>, std::string> PluginFile(
      const std::string&) override {
    return std::string("fake");
  }
  void Refresh() override {}
};

}  // namespace gps::testing

#endif  // GPS_ENGINE_API_TESTS_FAKE_H_
