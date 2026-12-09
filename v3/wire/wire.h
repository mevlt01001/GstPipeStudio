// wire.h – the engine's answers as JSON lines, the form other programs read.
// Secret (C7): which keys and values a message has. v2's RunResult, ErrorReply, UpdateResult (Report) and the
// gps-inspect answers, unchanged.
#pragma once

#include <string>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "model/caps/caps.h"
#include "model/catalog/catalog.h"

namespace gps::wire {

struct ErrorReply {
    std::string error;  // a usage problem: the program did not run anything
};

std::string toJson(const engine::RunResult& result);  // {"status":"eos|error|timeout|interrupted|refused","message":..,"ms":..}
std::string toJson(const ErrorReply& reply);          // {"error":..}
// {"status":"ok|error|timeout|pad-missing","message","errorElement","ms","pads":[..],"missing":["e.pad"],
//  "refused":["src -> sink: reason"],"diagnostics":[..],"complete"}
std::string toJson(const engine::Report& report);

// ---- gps-inspect
struct FactoryList {
    std::vector<model::FactoryEntry> elements;
};
struct CompatibleFactories {
    std::vector<std::string> factories;
};
std::string toJson(const model::VersionInfo& v);    // {"gstreamer":{..},"nvidia":{..},"plugins":{..}}
std::string toJson(const FactoryList& list);        // {"elements":[{"factory",..,"nvidia"}]}
std::string toJson(const model::FactoryInfo& info); // the entry's keys flat, then description, author, padTemplates, properties
std::string toJson(const CompatibleFactories& c);   // {"factories":[..]}
// {"ok","error","text","structures"}: error "" when ok; text and structures empty when not.
std::string toJson(const std::variant<model::ParsedCaps, std::string>& caps);

}  // namespace gps::wire
