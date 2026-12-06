// wire.cpp – see wire.h.
#include "wire/wire.h"

#include "json/json.h"

namespace gps::wire {
namespace {

const char* statusOf(engine::RunResult::End end) {
    using End = engine::RunResult::End;
    switch (end) {
        case End::Eos: return "eos";
        case End::Interrupted: return "interrupted";
        case End::Timeout: return "timeout";
        case End::Error: return "error";
        case End::Refused: return "refused";
    }
    return "error";
}

}  // namespace

std::string toJson(const engine::RunResult& r) {
    json::Writer w;
    w.beginObject().key("status").string(statusOf(r.end)).key("message").string(r.message).key("ms").number(r.ms).end();
    return w.str();
}

std::string toJson(const ErrorReply& reply) {
    json::Writer w;
    w.beginObject().key("error").string(reply.error).end();
    return w.str();
}

}  // namespace gps::wire
