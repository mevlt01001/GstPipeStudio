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

const char* statusOf(engine::Report::Status s) {
    using S = engine::Report::Status;
    switch (s) {
        case S::Ok: return "ok";
        case S::Error: return "error";
        case S::Timeout: return "timeout";
        case S::PadMissing: return "pad-missing";
    }
    return "error";
}

const char* presenceOf(engine::PadReport::Presence p) {
    using P = engine::PadReport::Presence;
    return p == P::Always ? "always" : p == P::Request ? "request" : "sometimes";
}

void strings(json::Writer& w, const std::vector<std::string>& values) {
    w.beginArray();
    for (const std::string& v : values) w.string(v);
    w.end();
}

void structure(json::Writer& w, const model::CapsStructure& s) {
    w.beginObject().key("media").string(s.media).key("features");
    strings(w, s.features);
    w.key("fields").beginArray();
    for (const model::CapsField& f : s.fields) {
        w.beginObject().key("name").string(f.name).key("type").string(f.type).key("kind").string(f.kind).key("values");
        strings(w, f.values);
        w.end();
    }
    w.end().end();
}

void pad(json::Writer& w, const engine::PadReport& p) {
    w.beginObject().key("element").string(p.element).key("pad").string(p.pad).key("identity").string(p.identity)
        .key("template").string(p.templateName).key("presence").string(presenceOf(p.presence)).key("isSrc").boolean(p.isSrc)
        .key("linked").boolean(p.linked).key("temporaryEnd").boolean(p.temporaryEnd).key("unknownData").boolean(p.unknownData)
        .key("caps").string(p.caps).key("allowed").string(p.allowed).key("allowedStructures").beginArray();
    for (const model::CapsStructure& s : p.allowedStructures) structure(w, s);
    w.end().end();
}

}  // namespace

std::string toJson(const engine::Report& r) {
    json::Writer w;
    w.beginObject().key("status").string(statusOf(r.status)).key("message").string(r.message)
        .key("errorElement").string(r.errorElement).key("ms").number(r.ms).key("pads").beginArray();
    for (const engine::PadReport& p : r.pads) pad(w, p);
    w.end().key("missing").beginArray();
    for (const model::SrcPadKey& m : r.missing) w.string(model::displayName(m));
    w.end().key("refused").beginArray();
    for (const engine::LinkRefusal& f : r.refused) w.string(model::displayName(f.src) + " -> " + model::displayName(f.sink) + ": " + f.reason);
    w.end().key("diagnostics").beginArray();
    for (const engine::Diagnostic& d : r.diagnostics)
        w.beginObject().key("element").string(d.element).key("pad").string(d.pad).key("message").string(d.message).key("isError").boolean(d.isError).end();
    w.end().key("complete").boolean(r.complete).end();
    return w.str();
}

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
