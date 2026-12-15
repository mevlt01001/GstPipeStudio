// workshop.cc – the tools of the custom elements: list, define, read, write,
// build. See table.h.
// SPDX-License-Identifier: MIT
#include "forge/workshop/workshop.h"

#include "ai/tools/table.h"
#include "forge/spec/spec.h"
#include "wire/wire.h"

namespace gps::ai {
namespace {

Answer said(const wire::ElementReply& reply) {
  const bool ok = reply.status == "ok";
  if (!ok && reply.id.empty())
    return {reply.message, false};  // nothing but why not
  return {wire::toJson(reply), ok};
}

}  // namespace

Answer listCustomPlugins(const Studio& studio, const json::Value&,
                         const Stop&) {
  return {wire::toJson(forge::listOf(studio.workshop.list()))};
}

Answer scaffoldCustomPlugin(const Studio& studio, const json::Value& arguments,
                            const Stop&) {
  const json::Value& given = *arguments.find("spec");
  const auto read = given.type == json::Value::Type::Object
                        ? forge::specOf(given)
                        : forge::specOf(given.text);
  if (auto* why = std::get_if<std::string>(&read)) return {*why, false};
  const auto& spec = std::get<forge::Spec>(read);
  for (const forge::Entry& e : studio.workshop.list()) {
    if (e.spec.id == spec.id)
      return said(forge::replyTo(studio.workshop.update(spec.id, spec)));
  }
  return said(forge::replyTo(studio.workshop.create(spec)));
}

Answer getCustomPluginCode(const Studio& studio, const json::Value& arguments,
                           const Stop&) {
  const std::string id = text(arguments, "id");
  const auto source = studio.workshop.source(id);
  if (auto* why = std::get_if<std::string>(&source)) return {*why, false};
  json::Writer w;
  w.beginObject().key("id").string(id).key("path").string(
      std::get<forge::Source>(source).path);
  return {
      w.key("code").string(std::get<forge::Source>(source).text).end().str()};
}

Answer updateCustomPluginCode(const Studio& studio,
                              const json::Value& arguments, const Stop&) {
  return said(forge::replyTo(studio.workshop.setSource(
      text(arguments, "id"), text(arguments, "source"))));
}

Answer buildCustomPlugin(const Studio& studio, const json::Value& arguments,
                         const Stop& stop) {
  const std::string id = text(arguments, "id");
  const auto built = forge::replyTo(studio.workshop.build(id, {}, stop), id);
  if (built.status != "ok" || stop()) return said(built);
  auto installed = forge::replyTo(studio.workshop.install(id), id);
  installed.diagnostics = built.diagnostics;
  return said(installed);
}

}  // namespace gps::ai
