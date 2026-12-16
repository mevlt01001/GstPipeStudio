// catalog.cc – the tools of the installed elements: search, inspect. See
// table.h.
// SPDX-License-Identifier: MIT
#include "model/catalog/catalog.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "ai/tools/table.h"
#include "ai/tools/tools.h"
#include "engine/api/api.h"
#include "wire/wire.h"

namespace gps::ai {
namespace {

std::string Lower(std::string text) {
  for (char& c : text) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return text;
}

// As it is searched: "H.264" is found by h264.
std::string Plain(const std::string& text) {
  std::string out = Lower(text);
  out.erase(std::remove_if(out.begin(), out.end(),
                           [](unsigned char c) { return !std::isalnum(c); }),
            out.end());
  return out;
}

// How well an element answers the query: 0 the best, -1 not at all.
int Fit(const model::FactoryEntry& e, const std::string& query) {
  const std::string name = Plain(e.factory);
  if (query.empty() || name == query) return 0;
  const size_t at = name.find(query);
  if (at != std::string::npos) return at == 0 ? 1 : 2;
  for (const std::string& other : {e.long_name, e.klass, e.plugin}) {
    if (Plain(other).find(query) != std::string::npos) return 3;
  }
  return -1;
}

bool Plays(const model::FactoryEntry& e, const std::string& role) {
  if (role == "source") return e.is_source;
  if (role == "sink") return e.is_sink;
  if (role == "filter") return !e.is_source && !e.is_sink;
  return true;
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

Answer SearchElements(const Studio& studio, const json::Value& arguments,
                      const Stop& stop) {
  const std::string query = Plain(Text(arguments, "query")),
                    role = Text(arguments, "role"),
                    caps = Lower(Text(arguments, "caps"));
  std::vector<std::pair<int, model::FactoryEntry>> found;
  for (const model::FactoryEntry& e : studio.engine.Factories()) {
    if (stop()) return {"cancelled", false};
    const int fits = Fit(e, query);
    if (fits >= 0 && Plays(e, role) &&
        (caps.empty() || Carries(studio.engine, e, caps))) {
      found.emplace_back(fits, e);
    }
  }
  std::stable_sort(
      found.begin(), found.end(),
      [](const auto& a, const auto& b) { return a.first < b.first; });

  wire::FoundElements answer;
  answer.total = static_cast<int>(found.size());
  const auto limit = static_cast<size_t>(
      std::clamp(Number(arguments, "limit", 50), 1.0, 200.0));
  for (size_t i = 0; i < found.size() && i < limit; ++i) {
    answer.elements.push_back(found[i].second);
  }
  return {wire::ToJson(answer)};
}

Answer InspectElement(const Studio& studio, const json::Value& arguments,
                      const Stop&) {
  const auto answer = studio.engine.Factory(Text(arguments, "factory"));
  if (auto* why = std::get_if<std::string>(&answer)) return {*why, false};
  return {wire::ToJson(std::get<model::FactoryInfo>(answer))};
}

}  // namespace gps::ai
