// server.cc – the protocol's methods. See tools.h.
// SPDX-License-Identifier: MIT
#include <cstdio>
#include <functional>
#include <iterator>
#include <string>

#include "ai/tools/desk.h"
#include "ai/tools/table.h"
#include "ai/tools/tools.h"
#include "ai/transport/transport.h"
#include "json/json.h"
#include "os/clock/clock.h"

namespace gps::ai {
namespace {

constexpr int kNoMethod = -32601, kBadParams = -32602;
constexpr int kTurns = 3;  // of one edit, while the user edits too
const char* const kVersions[] = {
    "2024-11-05", "2025-03-26",
    "2025-06-18"};  // the protocol's; the last one when a client asks for
                    // another

std::string ToolResult(const Answer& answer) {
  json::Writer w;
  w.BeginObject()
      .Key("content")
      .BeginArray()
      .BeginObject()
      .Key("type")
      .String("text")
      .Key("text")
      .String(answer.text)
      .End()
      .End();
  return w.Key("isError").Boolean(!answer.ok).End().str();
}

// On the document it is about: the window's is asked for first, and gets what
// was changed.
Answer Do(const Tool& tool, const Studio& studio, const json::Value& arguments,
          const Stop& stop) {
  Desk* desk = studio.desk;
  if (desk == nullptr) return tool.run(studio, arguments, stop);
  for (int turn = 0; turn < kTurns; ++turn) {
    if (const auto why = desk->Take(tool.document)) {
      return {*why, false, "", /*tried=*/false};
    }
    Answer answer = tool.run(studio, arguments, stop);
    if (!answer.ok || tool.run != EditPipeline) return answer;
    switch (desk->Give(stop)) {
      case Desk::Given::kDone:
        return answer;
      case Desk::Given::kNo:
        return {"nothing was changed: " + desk->why(), false};
      case Desk::Given::kAgain:
        break;
    }
  }
  return {
      "nothing was changed: the user is changing the document; call "
      "get_pipeline_state, then try again",
      false, "", /*tried=*/false};
}

// What a deed is about, with what the tool was asked for put in.
std::string About(std::string what, const json::Value& arguments) {
  for (size_t at = what.find("{/"); at != std::string::npos;
       at = what.find("{/")) {
    const size_t end = what.find('}', at);
    const std::string key = what.substr(at + 1, end - at - 1);
    const json::Value* given = json::At(arguments, key);
    std::string text = given ? TextOf(*given) : "";
    if (key == "/path") text = text.substr(text.rfind('/') + 1);
    what.replace(at, end + 1 - at, text);
  }
  return what;
}

// The reason in an answer that is one: its first line, or the message of a
// reply in JSON.
std::string Reason(const std::string& text) {
  const auto reply = json::Parse(text);
  const json::Value* message = reply ? reply->Find("message") : nullptr;
  const std::string& why = message ? message->text : text;
  return why.substr(0, why.find('\n'));
}

std::string Told(const Tool& tool, const json::Value& arguments,
                 const Answer& answer) {
  const Deed& deed = tool.deed;
  if (!answer.tried) return "";
  if (deed.None() || !answer.told.empty()) return answer.told;
  const std::string what = About(deed.what, arguments);
  if (answer.ok) return deed.done + " " + what;
  const std::string why = Reason(answer.text);
  return "could not " + deed.verb + " " + what + (why.empty() ? "" : ": ") +
         why;
}

Answer Call(const Studio& studio, const std::string& name,
            const json::Value& params, const Stop& stop) {
  for (const Tool& t : Tools()) {
    if (t.name != name) continue;
    json::Value none;
    none.type = json::Value::Type::kObject;
    const json::Value* sent = Given(params, "arguments");
    const json::Value& arguments = sent ? *sent : none;
    if (arguments.type != json::Value::Type::kObject) {
      return {name + ": arguments must be an object", false};
    }
    if (auto why = Problem(t.arguments, arguments)) {
      return {name + ": " + *why, false};
    }
    Answer answer = Do(t, studio, arguments, stop);
    answer.told = Told(t, arguments, answer);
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
      .Key("code")
      .Integer(reply.code)
      .Key("message")
      .String(reply.why)
      .End()
      .str();
}

}  // namespace

std::string Server::Initialize(const json::Value& params) {
  if (const json::Value* client = Given(params, "clientInfo")) {
    if (Given(*client, "name")) clientName_ = Text(*client, "name");
    clientVersion_ = Text(*client, "version");
    if (studio_.desk) studio_.desk->set_client(clientName_);
  }
  std::string version = std::end(kVersions)[-1];
  for (const char* known : kVersions) {
    if (Text(params, "protocolVersion") == known) version = known;
  }
  json::Writer w;
  w.BeginObject()
      .Key("protocolVersion")
      .String(version)
      .Key("capabilities")
      .BeginObject();
  for (const char* offered : {"tools", "resources", "prompts"}) {
    w.Key(offered).BeginObject().End();
  }
  w.End()
      .Key("serverInfo")
      .BeginObject()
      .Key("name")
      .String("gps-mcp")
      .Key("version")
      .String(version_)
      .End();
  return w.Key("instructions").String(Briefing()).End().str();
}

Server::Outcome Server::outcome(const Request& request, const Stop& stop) {
  const std::string& method = request.method;
  const json::Value& params = request.params;
  auto result = [](const std::string& json) { return Reply{json, 0, ""}; };
  auto error = [](int code, const std::string& target, const std::string& why) {
    return Outcome{{"", code, why}, target, why};
  };

  if (method == "initialize") return {result(Initialize(params)), ""};
  if (method == "tools/list") return {result(ToolList()), ""};
  if (method == "resources/list") return {result(ResourceList()), ""};
  if (method == "prompts/list") return {result(PromptList()), ""};
  if (method == "tools/call") {
    const std::string name = Text(params, "name");
    const Answer answer = Call(studio_, name, params, stop);
    return {result(ToolResult(answer)), name, answer.ok ? "" : answer.text,
            answer.told};
  }
  if (method == "resources/read") {
    const std::string uri = Text(params, "uri");
    if (studio_.desk) studio_.desk->Take(Use::kLooks);
    const auto content = resource(studio_, uri, stop);
    return content ? Outcome{result(*content), uri}
                   : error(kBadParams, uri, "Unknown resource: " + uri);
  }
  if (method == "prompts/get") {
    const std::string name = Text(params, "name");
    const json::Value* arguments = Given(params, "arguments");
    const auto content = prompt(name, arguments ? *arguments : json::Value{});
    return content ? Outcome{result(*content), name}
                   : error(kBadParams, name, "Unknown prompt: " + name);
  }
  return error(kNoMethod, "", "Method not found: " + method);
}

Reply Server::answer(const Request& request,
                     const std::function<bool()>& stop) {
  const os::Moment began = os::Now();
  const Outcome o = outcome(request, stop);
  const std::string& method = request.method;
  if (method == "initialize" || method == "tools/call" ||
      method == "resources/read" || method == "prompts/get") {
    const char* mode =
        studio_.desk && studio_.desk->live() ? "window" : "headless";
    const auto why =
        log_.Record({clientName_, clientVersion_, mode, method, o.target,
                     request.line, ContentOf(o.reply), os::MsSince(began),
                     o.error.empty(), o.error, o.told});
    if (why && !logFailed_) {
      std::fprintf(stderr, "the audit log is not kept: %s\n", why->c_str());
    }
    logFailed_ = logFailed_ || why;
  }
  return o.reply;
}

}  // namespace gps::ai
