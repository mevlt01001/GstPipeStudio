// server.cc – the protocol's methods. See tools.h.
// SPDX-License-Identifier: MIT
#include <chrono>
#include <cstdio>
#include <functional>
#include <iterator>
#include <string>

#include "ai/tools/table.h"
#include "ai/tools/tools.h"
#include "ai/transport/transport.h"
#include "json/json.h"

namespace gps::ai {
namespace {

constexpr int kNoMethod = -32601, kBadParams = -32602;
const char* const kVersions[] = {
    "2024-11-05", "2025-03-26",
    "2025-06-18"};  // the protocol's; the last one when a client asks for
                    // another

std::string ToolResult(const Answer& answer) {
  json::Writer w;
  w.BeginObject()
      .key("content")
      .BeginArray()
      .BeginObject()
      .key("type")
      .string("text")
      .key("text")
      .string(answer.text)
      .end()
      .end();
  return w.key("isError").boolean(!answer.ok).end().str();
}

Answer call(const Studio& studio, const std::string& name,
            const json::Value& params, const Stop& stop) {
  for (const Tool& t : tools()) {
    if (t.name != name) continue;
    json::Value none;
    none.type = json::Value::Type::kObject;
    const json::Value* sent = given(params, "arguments");
    const json::Value& arguments = sent ? *sent : none;
    if (arguments.type != json::Value::Type::kObject) {
      return {name + ": arguments must be an object", false};
    }
    if (auto why = problem(t.arguments, arguments)) {
      return {name + ": " + *why, false};
    }
    Answer answer = t.run(studio, arguments, stop);
    if (!answer.ok) answer.text = name + ": " + answer.text;
    return answer;
  }
  return {"Unknown tool: " + name, false};
}

// What the log keeps of an answer.
std::string ContentOf(const Reply& reply) {
  if (reply.code == 0) return reply.result;
  json::Writer w;
  return w.BeginObject()
      .key("code")
      .integer(reply.code)
      .key("message")
      .string(reply.why)
      .end()
      .str();
}

}  // namespace

std::string Server::initialize(const json::Value& params) {
  if (const json::Value* client = given(params, "clientInfo")) {
    if (given(*client, "name")) clientName_ = text(*client, "name");
    clientVersion_ = text(*client, "version");
  }
  std::string version = std::end(kVersions)[-1];
  for (const char* known : kVersions) {
    if (text(params, "protocolVersion") == known) version = known;
  }
  json::Writer w;
  w.BeginObject()
      .key("protocolVersion")
      .string(version)
      .key("capabilities")
      .BeginObject();
  for (const char* offered : {"tools", "resources", "prompts"}) {
    w.key(offered).BeginObject().end();
  }
  w.end()
      .key("serverInfo")
      .BeginObject()
      .key("name")
      .string("gps-mcp")
      .key("version")
      .string(version_)
      .end();
  return w.key("instructions").string(briefing()).end().str();
}

Server::Outcome Server::outcome(const Request& request, const Stop& stop) {
  const std::string& method = request.method;
  const json::Value& params = request.params;
  auto result = [](const std::string& json) { return Reply{json, 0, ""}; };
  auto error = [](int code, const std::string& target, const std::string& why) {
    return Outcome{{"", code, why}, target, why};
  };

  if (method == "initialize") return {result(initialize(params)), ""};
  if (method == "tools/list") return {result(ToolList()), ""};
  if (method == "resources/list") return {result(ResourceList()), ""};
  if (method == "prompts/list") return {result(PromptList()), ""};
  if (method == "tools/call") {
    const std::string name = text(params, "name");
    const Answer answer = call(studio_, name, params, stop);
    return {result(ToolResult(answer)), name, answer.ok ? "" : answer.text};
  }
  if (method == "resources/read") {
    const std::string uri = text(params, "uri");
    const auto content = resource(studio_, uri, stop);
    return content ? Outcome{result(*content), uri}
                   : error(kBadParams, uri, "Unknown resource: " + uri);
  }
  if (method == "prompts/get") {
    const std::string name = text(params, "name");
    const json::Value* arguments = given(params, "arguments");
    const auto content = prompt(name, arguments ? *arguments : json::Value{});
    return content ? Outcome{result(*content), name}
                   : error(kBadParams, name, "Unknown prompt: " + name);
  }
  return error(kNoMethod, "", "Method not found: " + method);
}

Reply Server::answer(const Request& request,
                     const std::function<bool()>& stop) {
  const auto began = std::chrono::steady_clock::now();
  const Outcome o = outcome(request, stop);
  const std::string& method = request.method;
  if (method == "initialize" || method == "tools/call" ||
      method == "resources/read" || method == "prompts/get") {
    const std::chrono::duration<double, std::chrono::milliseconds::period>
        took = std::chrono::steady_clock::now() - began;
    const auto why =
        log_.record({clientName_, clientVersion_, "headless", method, o.target,
                     request.line, ContentOf(o.reply), took.count(),
                     o.error.empty(), o.error});
    if (why && !logFailed_) {
      std::fprintf(stderr, "the audit log is not kept: %s\n", why->c_str());
    }
    logFailed_ = logFailed_ || why;
  }
  return o.reply;
}

}  // namespace gps::ai
