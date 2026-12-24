// tools.h – what an AI client can ask the studio, and the answers.
// Secret: the Model Context Protocol and everything offered through it: the
// tools and what they take, the resources, the prompts, the manual. What an
// answer about a pipeline looks like in JSON is wire's.
// SPDX-License-Identifier: MIT
#ifndef GPS_AI_TOOLS_TOOLS_H_
#define GPS_AI_TOOLS_TOOLS_H_

#include <functional>
#include <string>
#include <utility>

#include "ai/audit/audit.h"
#include "ai/tools/desk.h"
#include "ai/transport/transport.h"
#include "doc/session/session.h"
#include "engine/api/api.h"
#include "forge/workshop/workshop.h"
#include "json/json.h"

namespace gps::ai {

struct Studio {  // what the tools work with
  doc::Session& session;
  engine::Engine& engine;
  forge::Workshop& workshop;
  std::string package_kit;  // the folder of what a package is built with
  Desk* desk = nullptr;     // none: the document is this program's own
};

class Server {
 public:
  Server(Studio studio, AuditLog& log, std::string version)
      : studio_(std::move(studio)), log_(log), version_(std::move(version)) {}

  // Answers one request and records it when it is one to record. Not from two
  // threads at once: there is one document.
  Reply answer(const Request& request, const std::function<bool()>& stop);

 private:
  struct Outcome {
    Reply reply;
    std::string target;      // which tool, resource or prompt
    std::string error = {};  // "": it went well
    std::string told = {};   // for the user; "": nothing was done
  };
  Outcome outcome(const Request& request, const std::function<bool()>& stop);
  std::string Initialize(const json::Value& params);

  Studio studio_;
  AuditLog& log_;
  std::string version_;
  std::string clientName_ = "unknown", clientVersion_;
  bool logFailed_ = false;
};

}  // namespace gps::ai

#endif  // GPS_AI_TOOLS_TOOLS_H_
