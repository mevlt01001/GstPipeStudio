// workshop.cc – the tools of the custom elements: list, define, read, write,
// build. See table.h.
// SPDX-License-Identifier: MIT
#include "forge/workshop/workshop.h"

#include <variant>

#include "ai/tools/table.h"
#include "ai/tools/tools.h"
#include "forge/spec/spec.h"
#include "forge/store/store.h"
#include "json/json.h"
#include "wire/wire.h"

namespace gps::ai {
namespace {

Answer said(const wire::ElementReply& reply) {
  const bool ok = reply.status == "ok";
  if (!ok && reply.id.empty()) {
    return {reply.message, false};  // nothing but why not
  }
  return {wire::ToJson(reply), ok};
}

}  // namespace

Answer ListCustomPlugins(const Studio& studio, const json::Value&,
                         const Stop&) {
  return {wire::ToJson(forge::ListOf(studio.workshop.list()))};
}

Answer ScaffoldCustomPlugin(const Studio& studio, const json::Value& arguments,
                            const Stop&) {
  const json::Value& given = *arguments.find("spec");
  const auto read = given.type == json::Value::Type::kObject
                        ? forge::SpecOf(given)
                        : forge::SpecOf(given.text);
  if (auto* why = std::get_if<std::string>(&read)) return {*why, false};
  const auto& spec = std::get<forge::Spec>(read);
  for (const forge::Entry& e : studio.workshop.list()) {
    if (e.spec.id == spec.id) {
      return said(forge::ReplyTo(studio.workshop.update(spec.id, spec)));
    }
  }
  return said(forge::ReplyTo(studio.workshop.create(spec)));
}

Answer GetCustomPluginCode(const Studio& studio, const json::Value& arguments,
                           const Stop&) {
  const std::string id = text(arguments, "id");
  const auto source = studio.workshop.source(id);
  if (auto* why = std::get_if<std::string>(&source)) return {*why, false};
  json::Writer w;
  w.BeginObject().key("id").string(id).key("path").string(
      std::get<forge::Source>(source).path);
  return {
      w.key("code").string(std::get<forge::Source>(source).text).end().str()};
}

Answer UpdateCustomPluginCode(const Studio& studio,
                              const json::Value& arguments, const Stop&) {
  return said(forge::ReplyTo(studio.workshop.SetSource(
      text(arguments, "id"), text(arguments, "source"))));
}

Answer BuildCustomPlugin(const Studio& studio, const json::Value& arguments,
                         const Stop& stop) {
  const std::string id = text(arguments, "id");
  const auto built = forge::ReplyTo(studio.workshop.build(id, {}, stop), id);
  if (built.status != "ok" || stop()) return said(built);
  auto installed = forge::ReplyTo(studio.workshop.install(id), id);
  installed.diagnostics = built.diagnostics;
  return said(installed);
}

}  // namespace gps::ai
