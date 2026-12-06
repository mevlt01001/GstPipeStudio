// wire.h – the engine's answers as JSON lines, the form other programs read.
// Secret (C7): which keys and values a message has. Step 1: v2's RunResult and ErrorReply, unchanged.
#pragma once

#include <string>

#include "engine/api/api.h"

namespace gps::wire {

struct ErrorReply {
    std::string error;  // a usage problem: the program did not run anything
};

std::string toJson(const engine::RunResult& result);  // {"status":"eos|error|timeout|interrupted|refused","message":..,"ms":..}
std::string toJson(const ErrorReply& reply);          // {"error":..}

}  // namespace gps::wire
