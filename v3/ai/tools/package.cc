// package.cc – the tools that make the document into a library for other
// programs. See table.h.
// SPDX-License-Identifier: MIT
#include "ship/package/package.h"

#include <string>
#include <utility>
#include <variant>

#include "ai/tools/table.h"
#include "ai/tools/tools.h"
#include "model/plan/plan.h"
#include "wire/wire.h"

namespace gps::ai {
namespace {

std::variant<ship::Order, std::string> OrderOf(const Studio& studio,
                                               const json::Value& arguments) {
  auto plan = studio.session.plan();
  if (auto* why = std::get_if<std::string>(&plan)) return *why;
  return ship::Order{text(arguments, "moduleName"), text(arguments, "version"),
                     text(arguments, "description"),
                     std::move(std::get<model::Plan>(plan)),
                     studio.workshop.InstalledModules()};
}

}  // namespace

Answer ExportPipelineSo(const Studio& studio, const json::Value& arguments,
                        const Stop& stop) {
  const std::string folder = text(arguments, "outputDir");
  if (!folder.empty() && folder[0] != '/') {
    return {"outputDir " + folder + " is not a full path; it must start with /",
            false};
  }
  const auto order = OrderOf(studio, arguments);
  if (auto* why = std::get_if<std::string>(&order)) return {*why, false};
  const auto outcome =
      ship::package(studio.engine, std::get<ship::Order>(order),
                    {studio.package_kit, folder}, {}, stop);
  if (!outcome.package && outcome.diagnostics.empty()) {
    return {outcome.message, false};
  }
  return {wire::ToJson(ship::ReplyTo(outcome)), outcome.package.has_value()};
}

Answer GenerateHostIntegrationPrompt(const Studio& studio,
                                     const json::Value& arguments,
                                     const Stop&) {
  const auto order = OrderOf(studio, arguments);
  if (auto* why = std::get_if<std::string>(&order)) return {*why, false};
  const auto guide = ship::GuideOf(studio.engine, std::get<ship::Order>(order));
  if (auto* why = std::get_if<std::string>(&guide)) return {*why, false};
  const std::string audience = text(arguments, "targetAudience"),
                    notes = text(arguments, "extraNotes");
  return {
      "**For:** " +
      (audience.empty() ? "the team that builds the host program" : audience) +
      "\n\n" + std::get<ship::Guide>(guide).text +
      (notes.empty() ? "" : "\n## Notes\n\n" + notes + "\n")};
}

}  // namespace gps::ai
