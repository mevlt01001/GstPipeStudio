// catalog.cc – the tools of the installed elements: search, inspect. See
// table.h.
// SPDX-License-Identifier: MIT
#include "model/catalog/catalog.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <string>
#include <variant>
#include <vector>

#include "ai/tools/table.h"
#include "ai/tools/tools.h"
#include "engine/api/api.h"
#include "model/factoryfilter/factoryfilter.h"
#include "wire/wire.h"

namespace gps::ai {
namespace {

std::string Lower(std::string text) {
  for (char& c : text) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return text;
}

bool Carries(engine::Catalog& catalog, const model::FactoryEntry& e,
             const std::string& caps) {
  const auto answer = catalog.Factory(e.factory);
  const auto* info = std::get_if<model::FactoryInfo>(&answer);
  return info &&
         std::any_of(info->pad_templates.begin(), info->pad_templates.end(),
                     [&](const auto& t) {
                       return Lower(t.caps).find(caps) != std::string::npos;
                     });
}

}  // namespace

// The manual's rule, where it is needed: what is not known is not guessed.
const char* const kNothingFound =
    "Nothing installed matches. When other words find nothing either, do not "
    "guess how it is done: search the web, GStreamer's documentation first. "
    "Without web search say so, and ask the user for a page or a file that "
    "tells it.";

Answer SearchElements(const Studio& studio, const json::Value& arguments,
                      const Stop& stop) {
  model::FactoryFilter filter;
  filter.text = Text(arguments, "query");
  filter.role = model::RoleNamed(Text(arguments, "role"))
                    .value_or(model::RoleChoice::kAny);
  const std::string caps = Lower(Text(arguments, "caps"));
  std::vector<model::FactoryEntry> found =
      model::Filtered(filter, studio.engine.Factories());
  if (!caps.empty()) {
    std::erase_if(found, [&](const model::FactoryEntry& e) {
      return stop() || !Carries(studio.engine, e, caps);
    });
  }
  if (stop()) return {"cancelled", false};

  wire::FoundElements answer;
  answer.total = static_cast<int>(found.size());
  const auto limit = static_cast<std::size_t>(
      std::clamp(Number(arguments, "limit", 50), 1.0, 200.0));
  for (std::size_t i = 0; i < found.size() && i < limit; ++i) {
    answer.elements.push_back(found[i]);
  }
  if (found.empty()) answer.message = kNothingFound;
  return {wire::ToJson(answer)};
}

Answer InspectElement(const Studio& studio, const json::Value& arguments,
                      const Stop&) {
  const auto answer = studio.engine.Factory(Text(arguments, "factory"));
  if (auto* why = std::get_if<std::string>(&answer)) return {*why, false};
  return {wire::ToJson(std::get<model::FactoryInfo>(answer))};
}

}  // namespace gps::ai
