// fake.h – an engine for tests of what asks one: it knows the factories it is
// given and answers what it is told to.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_ENGINE_API_TESTS_FAKE_H_
#define GPS_V3_ENGINE_API_TESTS_FAKE_H_

#include <algorithm>
#include <functional>
#include <map>
#include <string>

#include "engine/api/api.h"

namespace gps::testing {

struct FakeEngine : engine::Engine {
  std::map<std::string, model::FactoryInfo> known;
  std::function<engine::Report(const model::Plan&, const engine::CancelToken&)>
      onValidate;
  std::function<engine::RunHandle(const model::Plan&, const engine::RunOptions&,
                                  std::shared_ptr<engine::RunObserver>)>
      onRun;
  std::function<std::variant<model::Imported, std::string>(const std::string&)>
      onImport;

  // pads: "sink|<src_%u?"; '<' a src pad, '?' at the end Request, '~'
  // Sometimes, else Always. properties: "-name" read-only.
  void knows(const std::string& factory, const std::string& pads,
             const std::vector<std::string>& properties = {}) {
    model::FactoryInfo info;
    info.entry.factory = factory;
    info.entry.isSource = true;
    for (size_t at = 0; at < pads.size();) {
      const size_t bar = std::min(pads.find('|', at), pads.size());
      model::PadTemplateInfo t;
      t.name = pads.substr(at, bar - at);
      if (t.name.back() == '?') t.presence = model::PadPresence::Request;
      if (t.name.back() == '~') t.presence = model::PadPresence::Sometimes;
      if (t.presence != model::PadPresence::Always) t.name.pop_back();
      t.isSrc = t.name[0] == '<';
      if (t.isSrc)
        t.name.erase(0, 1);
      else
        info.entry.isSource = false;
      info.padTemplates.push_back(t);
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

  std::variant<model::FactoryInfo, std::string> factory(
      const std::string& name) override {
    const auto it = known.find(name);
    if (it == known.end()) return "factory " + name + " was not found";
    return it->second;
  }
  engine::Report validate(const model::Plan& plan,
                          const engine::ValidateOptions&,
                          const engine::CancelToken& cancel) override {
    return onValidate ? onValidate(plan, cancel) : engine::Report{};
  }

  std::vector<model::FactoryEntry> factories() override {
    std::vector<model::FactoryEntry> out;
    for (const auto& [name, info] : known) out.push_back(info.entry);
    return out;
  }
  engine::RunHandle run(
      const model::Plan& plan, const model::ParamValues&,
      const engine::RunOptions& options,
      std::shared_ptr<engine::RunObserver> observer) override {
    return onRun ? onRun(plan, options, std::move(observer))
                 : engine::RunHandle(nullptr);
  }
  std::variant<model::Imported, std::string> import(const std::string& text,
                                                    long) override {
    return onImport ? onImport(text) : "fake";
  }

  // Not asked by any of them.
  model::VersionInfo version() override { return {}; }
  std::variant<std::vector<std::string>, std::string> compatible(
      const std::string&) override {
    return std::string("fake");
  }
  std::variant<model::ParsedCaps, std::string> caps(
      const std::string&) override {
    return std::string("fake");
  }
  std::variant<std::vector<model::FactoryEntry>, std::string> pluginFile(
      const std::string&) override {
    return std::string("fake");
  }
  void refresh() override {}
};

}  // namespace gps::testing

#endif  // GPS_V3_ENGINE_API_TESTS_FAKE_H_
