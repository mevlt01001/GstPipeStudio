// wire_test.cc – v2's JSON shape of RunResult, ErrorReply and UpdateResult
// (Report); the worker protocol read back.
// SPDX-License-Identifier: MIT
#include "wire/wire.h"

#include "testing/check.h"

using End = gps::engine::RunResult::End;

int main() {
  CHECK_EQ(gps::wire::toJson(gps::engine::RunResult{End::Eos, "", "", 12.5}),
           std::string("{\"status\":\"eos\",\"message\":\"\",\"ms\":12.5}"));
  CHECK_EQ(
      gps::wire::toJson(
          gps::engine::RunResult{End::Refused, "a \"b\"", "a", 1}),
      std::string(
          "{\"status\":\"refused\",\"message\":\"a \\\"b\\\"\",\"ms\":1}"));
  CHECK_EQ(gps::wire::toJson(gps::wire::ErrorReply{"bad"}),
           std::string("{\"error\":\"bad\"}"));
  {  // gps-import's answer, v2's keys in v2's order; the worker's answer and
     // request read back
    CHECK_EQ(
        gps::wire::toJson(
            gps::wire::ImportReply{"ok", "", "pipeline0", 2, 1, {"w"}}),
        std::string(
            "{\"status\":\"ok\",\"message\":\"\",\"nativeName\":\"pipeline0\","
            "\"elements\":2,\"links\":1,\"warnings\":[\"w\"]}"));
    gps::model::Imported in, back;
    in.nativeName = "pipeline0";
    in.plan.elements = {
        {"d_0", "decodebin", {{"p", "a \"b\""}}, {{"src_%u", 2}}}};
    in.plan.links = {{{"d_0", "src_%u", 1}, {"m_1", "sink_%u"}, "", {}}};
    in.requestSink["m_1"]["sink_%u"] = 3;
    in.next = 2;
    in.warnings = {"w"};
    const auto frame = gps::wire::Frame::of(gps::wire::resultLine(in));
    CHECK(frame && frame->read(back));
    CHECK(back.nativeName == in.nativeName && back.plan == in.plan &&
          back.requestSink == in.requestSink && back.next == 2 &&
          back.warnings == in.warnings);
    gps::wire::Request q;
    q.op = gps::wire::Request::Op::Import;
    q.text = "videotestsrc ! fakesink";
    q.timeoutMs = 500;
    const auto read = gps::wire::requestOf(gps::wire::toJson(q));
    CHECK(read && read->op == q.op && read->text == q.text &&
          read->timeoutMs == 500);
  }
  {  // gps-monitor's line, v2's keys in v2's order; the worker's sample line
     // read back
    gps::engine::ElementMetrics m;
    m.element = "q";
    m.queueMs = 1.5;
    m.inputBuffers = 7;
    const gps::engine::MetricsSample s{250, {m}};
    CHECK_EQ(
        gps::wire::toJson(s),
        std::string(
            "{\"type\":\"sample\",\"elapsedMs\":250,\"elements\":[{\"element\":"
            "\"q\",\"ageMs\":null,\"queueMs\":1.5,\"processingMs\":null,"
            "\"pendingMs\":null,\"processingCycles\":0,\"dropRatePercent\":"
            "null,\"qosProcessed\":0,\"qosDropped\":0,"
            "\"inputBuffers\":7,\"outputBuffers\":0}]}"));
    const auto frame = gps::wire::Frame::of(gps::wire::sampleLine(s));
    gps::engine::MetricsSample back;
    CHECK(frame && frame->kind() == gps::wire::Frame::Kind::Sample &&
          frame->read(back));
    CHECK_EQ(gps::wire::toJson(back), gps::wire::toJson(s));
  }

  {  // gps-mcp: a document as it is shown
    gps::model::Graph g;
    g.add(gps::model::Graph::Element{
        "t", "tee", "", {{"p", "1"}}, {{"src_%u", 1}}, {{"unused", 1}}});
    g.add(gps::model::Graph::Link{
        {"t", "src_%u", 0}, {"m", "sink_%u"}, "video/x-raw", {{"xpos", "5"}}});
    g.add(gps::model::Graph::Expose{"x", "t", "p"});
    g.add(gps::model::Graph::Template{"cam#1",
                                      {{"template", "cam"}, {"prop.a", "b"}}});
    CHECK_EQ(
        gps::wire::toJson(g),
        std::string("{\"name\":\"pipeline\",\"elements\":[{\"name\":\"t\","
                    "\"factory\":\"tee\",\"group\":\"\",\"props\":{\"p\":\"1\"}"
                    ",\"requestSrc\":{\"src_%u\":1}}],"
                    "\"links\":[{\"srcElement\":\"t\",\"srcPad\":\"src_%u#0\","
                    "\"sinkElement\":\"m\",\"sinkPad\":\"sink_%u\",\"caps\":"
                    "\"video/x-raw\","
                    "\"sinkPadProps\":{\"xpos\":\"5\"}}],\"exposed\":[{"
                    "\"name\":\"x\",\"element\":\"t\",\"property\":\"p\"}],"
                    "\"templates\":[{\"id\":\"cam#1\",\"template\":\"cam\","
                    "\"parameters\":{\"a\":\"b\"}}]}"));
    CHECK_EQ(
        gps::wire::toJson(gps::wire::Probe{{End::Interrupted, "", "", 5}, {}}),
        std::string("{\"status\":\"interrupted\",\"message\":\"\",\"ms\":5,"
                    "\"elements\":[]}"));
    CHECK(gps::testing::contains(
        gps::wire::toJson(gps::wire::Validation{{}, {"k"}}),
        "\"complete\":false,\"left\":[\"k\"]}"));
    CHECK_EQ(gps::wire::toJson(gps::wire::FoundElements{{}, 3}),
             std::string("{\"elements\":[],\"total\":3}"));
  }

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
  p.allowedStructures = {{"image/jpeg",
                          {"memory:NVMM"},
                          {{"width", "gint", "range", {"1", "8"}}}}};
  r.pads = {p};
  r.missing = {{"dm", "audio_%u", 0}};
  r.refused = {{{"v", "src", -1}, {"k", "sink"}, "caps do not match"}};
  r.diagnostics = {{"dm", "audio_%u#0", "dm.audio_%u#0", false}};
  CHECK_EQ(wire::toJson(r),
           std::string(
               "{\"status\":\"pad-missing\",\"message\":\"m\",\"errorElement\":"
               "\"\",\"ms\":2,\"pads\":[{\"element\":\"dm\","
               "\"pad\":\"video_00\",\"identity\":\"video_%u#0\",\"template\":"
               "\"video_%u\",\"presence\":\"sometimes\","
               "\"isSrc\":true,\"linked\":false,\"temporaryEnd\":true,"
               "\"unknownData\":false,\"caps\":\"image/jpeg\",\"allowed\":\"\","
               "\"allowedStructures\":[{\"media\":\"image/"
               "jpeg\",\"features\":[\"memory:NVMM\"],\"fields\":[{\"name\":"
               "\"width\","
               "\"type\":\"gint\",\"kind\":\"range\",\"values\":[\"1\",\"8\"]}]"
               "}]}],\"missing\":[\"dm.audio_%u#0\"],"
               "\"refused\":[\"v.src -> k.sink: caps do not "
               "match\"],\"diagnostics\":[{\"element\":\"dm\",\"pad\":\"audio_%"
               "u#0\","
               "\"message\":\"dm.audio_%u#0\",\"isError\":false}],\"complete\":"
               "false}"));
  {  // the short form: a link that works is one line, an open pad says what it
     // could be
    engine::PadReport src = p, sink = p;
    src.linked = sink.linked = true;
    src.temporaryEnd = sink.temporaryEnd = sink.isSrc = false;
    src.pad = "good";
    sink.pad = "taken";
    engine::PadReport open = p;
    open.allowed = std::string(599, 'x') + "ğğ";
    const std::string text =
        wire::toJson(wire::Validation{{engine::Report::Status::Ok,
                                       "",
                                       "",
                                       0,
                                       {src, sink, open},
                                       {},
                                       {},
                                       {},
                                       true},
                                      {}});
    CHECK(testing::contains(
        text,
        "\"pads\":[{\"element\":\"dm\",\"pad\":\"good\",\"caps\":\"image/"
        "jpeg\"},{\"element\":\"dm\",\"pad\":\"video_00\",\"identity\":"));
    CHECK(testing::contains(text, std::string(599, 'x') + "…\",\"caps\"") &&
          !testing::contains(text, "taken") &&
          !testing::contains(text, "allowedStructures"));
  }

  // gps-inspect's caps answer has one shape for both outcomes
  CHECK_EQ(
      wire::toJson(
          std::variant<model::ParsedCaps, std::string>{std::string("bad")}),
      std::string(
          "{\"ok\":false,\"error\":\"bad\",\"text\":\"\",\"structures\":[]}"));
  CHECK_EQ(wire::toJson(wire::CompatibleFactories{{"a", "b"}}),
           std::string("{\"factories\":[\"a\",\"b\"]}"));
  // the worker protocol: what is written reads back the same
  wire::Request q;
  q.op = wire::Request::Op::Run;
  q.plan.elements = {
      {"t", "tee", {{"allow-not-linked", "true"}}, {{"src_%u", 2}}},
      {"k", "fakesink", {}, {}}};
  q.plan.links = {{{"t", "src_%u", 1},
                   {"k", "sink"},
                   "video/x-raw, width=(int)8",
                   {{"xpos", "3"}}}};
  q.plan.params = {{"n", "t", "name"}};
  q.values = {{"n", "x\ny"}};
  q.timeoutMs = 700;
  const auto plan = wire::planOf(wire::toJson(q.plan));
  CHECK(plan && *plan == q.plan);
  CHECK(!wire::planOf("[]") && !wire::planOf("not json"));
  auto back = wire::requestOf(wire::toJson(q));
  CHECK(back && back->op == q.op && back->plan == q.plan &&
        back->values == q.values && back->timeoutMs == 700);
  CHECK(!wire::requestOf("{\"op\":\"fly\"}") && !wire::requestOf("{}") &&
        !wire::requestOf("not json"));

  auto frame = wire::Frame::of(wire::resultLine(r));
  engine::Report r2;
  CHECK(frame && frame->kind() == wire::Frame::Kind::Result && frame->read(r2));
  CHECK_EQ(wire::toJson(r2), wire::toJson(r));
  CHECK(r2.refused.size() == 1 && r2.refused[0].reason == "caps do not match" &&
        (r2.refused[0].sink == model::SinkPadKey{"k", "sink"}));
  CHECK(r2.missing.size() == 1 &&
        (r2.missing[0] == model::SrcPadKey{"dm", "audio_%u", 0}));

  frame = wire::Frame::of(
      wire::resultLine(engine::RunResult{End::Error, "m", "src", 4}));
  engine::RunResult rr;
  CHECK(frame && frame->read(rr) && rr.end == End::Error &&
        rr.element == "src" && rr.message == "m" && rr.ms == 4);
  frame = wire::Frame::of(wire::logLine("PLAYING"));
  CHECK(frame && frame->kind() == wire::Frame::Kind::Log &&
        frame->text() == "PLAYING" && !frame->read(rr));
  frame = wire::Frame::of(wire::errorLine("no such element"));
  CHECK(frame && frame->kind() == wire::Frame::Kind::Error &&
        frame->text() == "no such element");
  CHECK(!wire::Frame::of("{\"other\":1}"));
  return gps::testing::finish("wire_test");
}
