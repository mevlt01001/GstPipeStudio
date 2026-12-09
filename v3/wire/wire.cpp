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

const char* presenceOf(model::PadPresence p) {
    using P = model::PadPresence;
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

void entryKeys(json::Writer& w, const model::FactoryEntry& e) {
    w.key("factory").string(e.factory).key("klass").string(e.klass).key("longName").string(e.longName).key("rank").integer(e.rank)
        .key("plugin").string(e.plugin).key("isSource").boolean(e.isSource).key("isSink").boolean(e.isSink)
        .key("hasAlwaysSrc").boolean(e.hasAlwaysSrc).key("hasAlwaysSink").boolean(e.hasAlwaysSink)
        .key("hasSometimesSrc").boolean(e.hasSometimesSrc).key("hasSometimesSink").boolean(e.hasSometimesSink)
        .key("hasRequestSrc").boolean(e.hasRequestSrc).key("hasRequestSink").boolean(e.hasRequestSink).key("nvidia").boolean(e.nvidia);
}

void property(json::Writer& w, const model::PropertyInfo& p) {
    w.beginObject().key("name").string(p.name).key("nick").string(p.nick).key("blurb").string(p.blurb).key("kind").string(p.kind)
        .key("typeName").string(p.typeName).key("default").string(p.defaultValue).key("min").string(p.min).key("max").string(p.max)
        .key("enumValues").beginArray();
    for (const model::EnumValue& v : p.enumValues) w.beginObject().key("nick").string(v.nick).key("name").string(v.name).key("value").string(v.value).end();
    w.end().key("readable").boolean(p.readable).key("writable").boolean(p.writable).key("construct").boolean(p.construct)
        .key("constructOnly").boolean(p.constructOnly).key("deprecated").boolean(p.deprecated).key("mutableReady").boolean(p.mutableReady)
        .key("mutablePaused").boolean(p.mutablePaused).key("mutablePlaying").boolean(p.mutablePlaying).end();
}

void properties(json::Writer& w, const std::vector<model::PropertyInfo>& all) {
    w.beginArray();
    for (const model::PropertyInfo& p : all) property(w, p);
    w.end();
}

void structureList(json::Writer& w, const std::vector<model::CapsStructure>& all) {
    w.beginArray();
    for (const model::CapsStructure& s : all) structure(w, s);
    w.end();
}

}  // namespace

std::string toJson(const model::VersionInfo& v) {
    json::Writer w;
    w.beginObject().key("gstreamer").beginObject().key("version").string(v.gstreamer.version).key("major").integer(v.gstreamer.major)
        .key("minor").integer(v.gstreamer.minor).key("micro").integer(v.gstreamer.micro).end()
        .key("nvidia").beginObject().key("present").boolean(v.nvidia.present).key("elements").integer(v.nvidia.elements).end()
        .key("plugins").beginObject().key("count").integer(v.plugins.count).key("elements").integer(v.plugins.elements).end().end();
    return w.str();
}

std::string toJson(const FactoryList& list) {
    json::Writer w;
    w.beginObject().key("elements").beginArray();
    for (const model::FactoryEntry& e : list.elements) {
        w.beginObject();
        entryKeys(w, e);
        w.end();
    }
    w.end().end();
    return w.str();
}

std::string toJson(const model::FactoryInfo& info) {
    json::Writer w;
    w.beginObject();
    entryKeys(w, info.entry);
    w.key("description").string(info.description).key("author").string(info.author).key("padTemplates").beginArray();
    for (const model::PadTemplateInfo& t : info.padTemplates) {
        w.beginObject().key("name").string(t.name).key("direction").string(t.isSrc ? "src" : "sink")
            .key("presence").string(presenceOf(t.presence)).key("caps").string(t.caps).key("structures");
        structureList(w, t.structures);
        w.key("padProperties");
        properties(w, t.padProperties);
        w.end();
    }
    w.end().key("properties");
    properties(w, info.properties);
    w.end();
    return w.str();
}

std::string toJson(const CompatibleFactories& c) {
    json::Writer w;
    w.beginObject().key("factories");
    strings(w, c.factories);
    w.end();
    return w.str();
}

std::string toJson(const std::variant<model::ParsedCaps, std::string>& caps) {
    const auto* ok = std::get_if<model::ParsedCaps>(&caps);
    json::Writer w;
    w.beginObject().key("ok").boolean(ok != nullptr).key("error").string(ok ? "" : std::get<std::string>(caps))
        .key("text").string(ok ? ok->text : "").key("structures");
    structureList(w, ok ? ok->structures : std::vector<model::CapsStructure>{});
    w.end();
    return w.str();
}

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
