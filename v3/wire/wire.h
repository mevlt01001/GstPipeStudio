// wire.h – the engine's answers as JSON lines, the form other programs read.
// Secret (C7): which keys and values a message has. v2's RunResult, ErrorReply and UpdateResult (Report), unchanged.
#pragma once

#include <string>

#include "engine/api/api.h"

namespace gps::wire {

struct ErrorReply {
    std::string error;  // a usage problem: the program did not run anything
};

std::string toJson(const engine::RunResult& result);  // {"status":"eos|error|timeout|interrupted|refused","message":..,"ms":..}
std::string toJson(const ErrorReply& reply);          // {"error":..}
// {"status":"ok|error|timeout|pad-missing","message","errorElement","ms","pads":[..],"missing":["e.pad"],
//  "refused":["src -> sink: reason"],"diagnostics":[..],"complete"}
std::string toJson(const engine::Report& report);

}  // namespace gps::wire
