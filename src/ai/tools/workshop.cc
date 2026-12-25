// workshop.cc – the tools of the custom elements: list, define, read, write
// (the file, a hole, the script, the blocks), check, build. See table.h.
// SPDX-License-Identifier: MIT
#include "forge/workshop/workshop.h"

#include <optional>
#include <string>
#include <variant>

#include "ai/tools/table.h"
#include "ai/tools/tools.h"
#include "forge/spec/spec.h"
#include "forge/store/store.h"
#include "forge/trial/trial.h"
#include "json/json.h"
#include "wire/wire.h"

namespace gps::ai {
namespace {

Answer Said(const wire::ElementReply& reply) {
  const bool ok = reply.status == "ok";
  if (!ok && reply.id.empty()) {
    return {reply.message, false};  // nothing but why not
  }
  return {wire::ToJson(reply), ok};
}

std::string HowToTry(const forge::Workshop& workshop, const std::string& id) {
  for (const forge::Entry& e : workshop.List()) {
    if (e.spec.id == id && !forge::WhyNoTrial(e.spec)) {
      return "try_custom_plugin plays it on a test picture.";
    }
  }
  return "Put it in the pipeline, linked, and play that with "
         "probe_pipeline_metrics.";
}

}  // namespace

Answer ListCustomPlugins(const Studio& studio, const json::Value&,
                         const Stop&) {
  return {wire::ToJson(forge::ListOf(studio.workshop.List()))};
}

Answer ScaffoldCustomPlugin(const Studio& studio, const json::Value& arguments,
                            const Stop&) {
  const json::Value& given = *arguments.Find("spec");
  const auto read = given.type == json::Value::Type::kObject
                        ? forge::SpecOf(given)
                        : forge::SpecOf(given.text);
  if (auto* why = std::get_if<std::string>(&read)) return {*why, false};
  const auto& spec = std::get<forge::Spec>(read);
  for (const forge::Entry& e : studio.workshop.List()) {
    if (e.spec.id == spec.id) {
      return Said(forge::ReplyTo(studio.workshop.Update(spec.id, spec)));
    }
  }
  return Said(forge::ReplyTo(studio.workshop.Create(spec)));
}

Answer GetCustomPluginCode(const Studio& studio, const json::Value& arguments,
                           const Stop&) {
  const std::string id = Text(arguments, "id");
  const auto source = studio.workshop.source(id);
  if (auto* why = std::get_if<std::string>(&source)) return {*why, false};
  json::Writer w;
  w.BeginObject().Key("id").String(id).Key("path").String(
      std::get<forge::Source>(source).path);
  return {
      w.Key("code").String(std::get<forge::Source>(source).text).End().str()};
}

Answer UpdateCustomPluginCode(const Studio& studio,
                              const json::Value& arguments, const Stop&) {
  return Said(forge::ReplyTo(studio.workshop.SetSource(
      Text(arguments, "id"), Text(arguments, "source"))));
}

Answer GetCustomPluginParts(const Studio& studio, const json::Value& arguments,
                            const Stop&) {
  const wire::ElementParts parts =
      studio.workshop.PartsOf(Text(arguments, "id"));
  return {wire::ToJson(parts), parts.status == "ok"};
}

Answer SetCustomPluginHole(const Studio& studio, const json::Value& arguments,
                           const Stop&) {
  const std::string id = Text(arguments, "id");
  return Said(forge::ReplyTo(studio.workshop.SetHole(
      id, Text(arguments, "hole"), Text(arguments, "text"))));
}

Answer GetCustomPluginScript(const Studio& studio, const json::Value& arguments,
                             const Stop&) {
  const wire::ElementScript script =
      studio.workshop.Script(Text(arguments, "id"));
  return {wire::ToJson(script), script.status == "ok"};
}

Answer SetCustomPluginScript(const Studio& studio, const json::Value& arguments,
                             const Stop&) {
  const wire::ElementScript script = studio.workshop.SetScript(
      Text(arguments, "id"), Text(arguments, "script"));
  return {wire::ToJson(script), script.status == "ok"};
}

Answer GetCustomPluginBlocks(const Studio& studio, const json::Value& arguments,
                             const Stop&) {
  const wire::ElementBlocks blocks =
      studio.workshop.Blocks(Text(arguments, "id"));
  return {wire::ToJson(blocks), blocks.status == "ok"};
}

Answer SetCustomPluginBlocks(const Studio& studio, const json::Value& arguments,
                             const Stop&) {
  const json::Value& given = *arguments.Find("blocks");
  const std::string text = given.type == json::Value::Type::kString
                               ? given.text
                               : json::Writer().value(given).str();
  const wire::ElementBlocks blocks =
      studio.workshop.SetBlocks(Text(arguments, "id"), text);
  return {wire::ToJson(blocks), blocks.status == "ok"};
}

Answer AnalyzeCustomPlugin(const Studio& studio, const json::Value& arguments,
                           const Stop& stop) {
  return Said(
      studio.workshop.Analyze(Text(arguments, "id"), std::nullopt, stop));
}

Answer BuildCustomPlugin(const Studio& studio, const json::Value& arguments,
                         const Stop& stop) {
  const std::string id = Text(arguments, "id");
  const auto built = forge::ReplyTo(studio.workshop.Build(id, {}, stop), id);
  if (built.status != "ok" || stop()) return Said(built);
  auto installed = forge::ReplyTo(studio.workshop.Install(id), id);
  installed.diagnostics = built.diagnostics;
  if (installed.status == "ok") {
    installed.message =
        "Built, not tried: that it compiles does not say that it works. " +
        HowToTry(studio.workshop, id);
  }
  if (studio.desk) studio.desk->Reread();
  return Said(installed);
}

Answer TryCustomPlugin(const Studio& studio, const json::Value& arguments,
                       const Stop& stop) {
  const std::string id = Text(arguments, "id");
  for (const forge::Entry& e : studio.workshop.List()) {
    if (e.spec.id != id) continue;
    const forge::Trial trial = forge::Try(studio.engine, e, stop);
    return {wire::ToJson(forge::ReplyTo(trial, id)), trial.why.empty()};
  }
  return {"There is no plugin " + id + ".", false};
}

}  // namespace gps::ai
