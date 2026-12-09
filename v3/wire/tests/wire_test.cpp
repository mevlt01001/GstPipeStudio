// wire_test.cpp – v2's JSON shape of RunResult, ErrorReply and UpdateResult (Report).
#include "testing/check.h"
#include "wire/wire.h"

using End = gps::engine::RunResult::End;

int main() {
    CHECK_EQ(gps::wire::toJson(gps::engine::RunResult{End::Eos, "", "", 12.5}), std::string("{\"status\":\"eos\",\"message\":\"\",\"ms\":12.5}"));
    CHECK_EQ(gps::wire::toJson(gps::engine::RunResult{End::Refused, "a \"b\"", "a", 1}),
             std::string("{\"status\":\"refused\",\"message\":\"a \\\"b\\\"\",\"ms\":1}"));
    CHECK_EQ(gps::wire::toJson(gps::wire::ErrorReply{"bad"}), std::string("{\"error\":\"bad\"}"));

    using namespace gps;
    engine::Report r;
    r.status = engine::Report::Status::PadMissing;
    r.message = "m";
    r.ms = 2;
    engine::PadReport p;
    p.element = "dm";
    p.pad = "video_00";
    p.identity = "video_%u#0";
    p.templateName = "video_%u";
    p.presence = model::PadPresence::Sometimes;
    p.isSrc = p.temporaryEnd = true;
    p.caps = "image/jpeg";
    p.allowedStructures = {{"image/jpeg", {"memory:NVMM"}, {{"width", "gint", "range", {"1", "8"}}}}};
    r.pads = {p};
    r.missing = {{"dm", "audio_%u", 0}};
    r.refused = {{{"v", "src", -1}, {"k", "sink"}, "caps do not match"}};
    r.diagnostics = {{"dm", "audio_%u#0", "dm.audio_%u#0", false}};
    CHECK_EQ(wire::toJson(r),
             std::string("{\"status\":\"pad-missing\",\"message\":\"m\",\"errorElement\":\"\",\"ms\":2,\"pads\":[{\"element\":\"dm\","
                         "\"pad\":\"video_00\",\"identity\":\"video_%u#0\",\"template\":\"video_%u\",\"presence\":\"sometimes\","
                         "\"isSrc\":true,\"linked\":false,\"temporaryEnd\":true,\"unknownData\":false,\"caps\":\"image/jpeg\",\"allowed\":\"\","
                         "\"allowedStructures\":[{\"media\":\"image/jpeg\",\"features\":[\"memory:NVMM\"],\"fields\":[{\"name\":\"width\","
                         "\"type\":\"gint\",\"kind\":\"range\",\"values\":[\"1\",\"8\"]}]}]}],\"missing\":[\"dm.audio_%u#0\"],"
                         "\"refused\":[\"v.src -> k.sink: caps do not match\"],\"diagnostics\":[{\"element\":\"dm\",\"pad\":\"audio_%u#0\","
                         "\"message\":\"dm.audio_%u#0\",\"isError\":false}],\"complete\":false}"));

    // gps-inspect's caps answer has one shape for both outcomes
    CHECK_EQ(wire::toJson(std::variant<model::ParsedCaps, std::string>{std::string("bad")}),
             std::string("{\"ok\":false,\"error\":\"bad\",\"text\":\"\",\"structures\":[]}"));
    CHECK_EQ(wire::toJson(wire::CompatibleFactories{{"a", "b"}}), std::string("{\"factories\":[\"a\",\"b\"]}"));
    return gps::testing::finish("wire_test");
}
