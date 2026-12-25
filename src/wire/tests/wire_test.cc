// wire_test.cc – the JSON shape of RunResult, ErrorReply and UpdateResult
// (Report); the worker protocol read back.
// SPDX-License-Identifier: MIT
#include "wire/wire.h"

#include <string>
#include <variant>

#include "engine/api/api.h"
#include "engine/explain/explain.h"
#include "model/caps/caps.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "testing/check.h"

using End = gps::engine::RunResult::End;

int main() {
  GPS_CHECK_EQ(
      gps::wire::ToJson(gps::engine::RunResult{End::kEos, "", "", 12.5}),
      std::string("{\"status\":\"eos\",\"message\":\"\",\"ms\":12.5}"));
  GPS_CHECK_EQ(
      gps::wire::ToJson(
          gps::engine::RunResult{End::kRefused, "a \"b\"", "a", 1}),
      std::string(
          "{\"status\":\"refused\",\"message\":\"a \\\"b\\\"\",\"ms\":1}"));
  GPS_CHECK_EQ(gps::wire::ToJson(gps::wire::ErrorReply{"bad"}),
               std::string("{\"error\":\"bad\"}"));
  {  // what is not installed: a run's answer, written and read back
    const gps::engine::RunResult r{
        gps::engine::RunResult::End::kError,
        "a b",
        "x",
        1,
        {{"a", "pkg", "", "a.", "sudo apt install pkg"},
         {"b", "", "c", "b?", ""}}};
    GPS_CHECK(gps::testing::Contains(
        gps::wire::ToJson(r),
        "\"notInstalled\":[{\"element\":\"a\",\"package\":\"pkg\","
        "\"similar\":\"\",\"text\":\"a.\",\"command\":\"sudo apt install "
        "pkg\"},"));
    GPS_CHECK(gps::testing::Contains(gps::wire::ToJson(r),
                                     "\"install\":\"sudo apt install pkg\"}"));
    gps::engine::RunResult back;
    const auto frame = gps::wire::Frame::Of(gps::wire::ResultLine(r));
    GPS_CHECK(frame && frame->Read(back) && back.absent == r.absent);
  }
  {  // gps-import's answer, its keys in their order; the worker's answer and
     // request read back
    GPS_CHECK_EQ(
        gps::wire::ToJson(gps::wire::ImportReply{
            "ok",
            "",
            "pipeline0",
            2,
            1,
            {"w"},
            "text",
            {{"nvinfer", "", "", "nvinfer is not installed.", ""}}}),
        std::string(
            "{\"status\":\"ok\",\"message\":\"\",\"nativeName\":\"pipeline0\","
            "\"elements\":2,\"links\":1,\"warnings\":[\"w\"],"
            "\"reader\":\"text\",\"notInstalled\":[{\"element\":\"nvinfer\","
            "\"package\":\"\",\"similar\":\"\",\"text\":\"nvinfer is not "
            "installed.\",\"command\":\"\"}],\"install\":\"\"}"));
    gps::model::Imported in, back;
    in.native_name = "pipeline0";
    in.plan.elements = {
        {"d_0", "decodebin", {{"p", "a \"b\""}}, {{"src_%u", 2}}}};
    in.plan.links = {{{"d_0", "src_%u", 1}, {"m_1", "sink_%u"}, "", {}}};
    in.request_sink["m_1"]["sink_%u"] = 3;
    in.next = 2;
    in.warnings = {"w"};
    in.as_written = true;
    in.not_installed = {"nvinfer"};
    const auto frame = gps::wire::Frame::Of(gps::wire::ResultLine(in));
    GPS_CHECK(frame && frame->Read(back));
    GPS_CHECK(back.native_name == in.native_name && back.plan == in.plan &&
              back.request_sink == in.request_sink && back.next == 2 &&
              back.warnings == in.warnings && back.as_written &&
              back.not_installed == in.not_installed);
    gps::wire::Request q;
    q.op = gps::wire::Request::Op::kImport;
    q.text = "videotestsrc ! fakesink";
    q.timeout_ms = 500;
    const auto read = gps::wire::RequestOf(gps::wire::ToJson(q));
    GPS_CHECK(read && read->op == q.op && read->text == q.text &&
              read->timeout_ms == 500);
  }
  {  // gps-monitor's line, its keys in their order; the worker's sample line
     // read back
    gps::engine::ElementMetrics m;
    m.element = "q";
    m.queue_ms = 1.5;
    m.queue_full = 0.5;
    m.lost_buffers = 3;
    m.input_buffers = 7;
    m.in_thread = 1;
    m.out_thread = 2;
    const gps::engine::MetricsSample s{250, {m}};
    GPS_CHECK_EQ(
        gps::wire::ToJson(s),
        std::string(
            "{\"type\":\"sample\",\"elapsedMs\":250,\"elements\":[{\"element\":"
            "\"q\",\"ageMs\":null,\"queueMs\":1.5,\"queueFull\":0.5,"
            "\"processingMs\":null,"
            "\"pendingMs\":null,\"waitingMs\":null,\"processingCycles\":0,"
            "\"dropRatePercent\":null,\"qosProcessed\":0,\"qosDropped\":0,"
            "\"lostBuffers\":3,"
            "\"inputBuffers\":7,\"outputBuffers\":0,"
            "\"inThread\":1,\"outThread\":2}]}"));
    const auto frame = gps::wire::Frame::Of(gps::wire::SampleLine(s));
    gps::engine::MetricsSample back;
    GPS_CHECK(frame && frame->kind() == gps::wire::Frame::Kind::kSample &&
              frame->Read(back));
    GPS_CHECK_EQ(gps::wire::ToJson(back), gps::wire::ToJson(s));
    const gps::engine::MetricsSample waits{5250, {}, {"q", "A queue"}};
    GPS_CHECK_EQ(gps::wire::ToJson(waits),
                 std::string("{\"type\":\"sample\",\"elapsedMs\":5250,"
                             "\"elements\":[],\"silence\":{\"element\":\"q\","
                             "\"message\":\"A queue\"}}"));
    const auto waiting = gps::wire::Frame::Of(gps::wire::SampleLine(waits));
    GPS_CHECK(waiting && waiting->Read(back) && back.silence == waits.silence);
  }

  {  // gps-monitor's last line: what set the pace, and the edit that helps
    using gps::engine::Explanation;
    gps::wire::RunSummary s;
    s.result.end = gps::engine::RunResult::End::kEos;
    GPS_CHECK(gps::wire::ToJson(s).ends_with(",\"explanation\":null}"));
    s.explanation =
        Explanation{Explanation::Kind::kTrouble, "a", "slow", "a queue",
                    gps::engine::QueueAfter{{"a", "src_%u", 1}}};
    GPS_CHECK(gps::wire::ToJson(s).ends_with(
        "\"explanation\":{\"kind\":\"trouble\",\"element\":\"a\","
        "\"what\":\"slow\",\"help\":\"a queue\",\"edit\":{"
        "\"op\":\"add_after\",\"factory\":\"queue\",\"element\":\"a\","
        "\"srcPad\":\"src_%u#1\"}}}"));
    s.explanation->remedy = gps::engine::SetProperty{"a", "sync", "false"};
    GPS_CHECK(gps::wire::ToJson(s).ends_with(
        "\"edit\":{\"op\":\"set_property\",\"element\":\"a\","
        "\"property\":\"sync\",\"value\":\"false\"}}}"));
    s.explanation->remedy = {};
    GPS_CHECK(gps::wire::ToJson(s).ends_with("\"edit\":null}}"));
  }

  {  // gps-mcp: a document as it is shown
    gps::model::Graph g;
    g.Add(gps::model::Graph::Element{
        "t", "tee", "", {{"p", "1"}}, {{"src_%u", 1}}, {{"unused", 1}}});
    g.Add(gps::model::Graph::Link{
        {"t", "src_%u", 0}, {"m", "sink_%u"}, "video/x-raw", {{"xpos", "5"}}});
    g.Add(gps::model::Graph::Expose{"x", "t", "p"});
    g.Add(gps::model::Graph::Template{"cam#1",
                                      {{"template", "cam"}, {"prop.a", "b"}}});
    GPS_CHECK_EQ(
        gps::wire::ToJson(g),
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
    GPS_CHECK_EQ(
        gps::wire::ToJson(
            gps::wire::Probe{{End::kInterrupted, "", "", 5}, {}, {}}),
        std::string("{\"status\":\"interrupted\",\"message\":\"\",\"ms\":5,"
                    "\"elements\":[],\"explanation\":null}"));
    GPS_CHECK(gps::testing::Contains(
        gps::wire::ToJson(gps::wire::Validation{{}, {"k"}}),
        "\"complete\":false,\"mend\":null,\"left\":[\"k\"]}"));
    GPS_CHECK_EQ(gps::wire::ToJson(gps::wire::FoundElements{{}, 3}),
                 std::string("{\"elements\":[],\"total\":3}"));
  }

  namespace engine = gps::engine;
  namespace model = gps::model;
  namespace testing = gps::testing;
  namespace wire = gps::wire;
  engine::Report r;
  r.status = engine::Report::Status::kPadMissing;
  r.message = "m";
  r.ms = 2;
  engine::PadReport p;
  p.element = "dm";
  p.pad = "video_00";
  p.identity = "video_%u#0";
  p.template_name = "video_%u";
  p.presence = model::PadPresence::kSometimes;
  p.is_src = p.temporary_end = true;
  p.caps = "image/jpeg";
  p.allowed_structures = {{"image/jpeg",
                           {"memory:NVMM"},
                           {{"width", "gint", "range", {"1", "8"}}}}};
  r.pads = {p};
  r.missing = {{"dm", "audio_%u", 0}};
  r.refused = {{{"v", "src", -1}, {"k", "sink"}, "caps do not match"}};
  r.diagnostics = {{"dm", "audio_%u#0", "dm.audio_%u#0", false, {"queue"}}};
  GPS_CHECK_EQ(
      wire::ToJson(r),
      std::string(
          "{\"status\":\"pad-missing\",\"message\":\"m\",\"errorElement\":"
          "\"\",\"ms\":2,\"pads\":[{\"element\":\"dm\","
          "\"pad\":\"video_00\",\"identity\":\"video_%u#0\",\"template\":"
          "\"video_%u\",\"presence\":\"sometimes\","
          "\"isSrc\":true,\"linked\":false,\"temporaryEnd\":true,"
          "\"unknownData\":false,\"spare\":false,\"caps\":\"image/"
          "jpeg\",\"allowed\":\"\","
          "\"allowedStructures\":[{\"media\":\"image/"
          "jpeg\",\"features\":[\"memory:NVMM\"],\"fields\":[{\"name\":"
          "\"width\","
          "\"type\":\"gint\",\"kind\":\"range\",\"values\":[\"1\",\"8\"]}]"
          "}]}],\"missing\":[\"dm.audio_%u#0\"],"
          "\"refused\":[\"v.src -> k.sink: caps do not "
          "match\"],\"diagnostics\":[{"
          "\"element\":\"dm\",\"pad\":\"audio_%"
          "u#0\","
          "\"message\":\"dm.audio_%u#0\",\"isError\":false,\"between\":"
          "[\"queue\"],\"beforeCaps\":false}],\"part\":false,"
          "\"complete\":false}"));
  {  // the short form: a link that works is one line, an open pad says what it
     // could be
    engine::PadReport src = p, sink = p;
    src.linked = sink.linked = true;
    src.temporary_end = sink.temporary_end = sink.is_src = false;
    src.pad = "good";
    sink.pad = "taken";
    src.caps =
        "image/jpeg, codec_data=(buffer)01ff, width=(int)[ 1, 9 ], "
        "chroma-site=(string)\"a, b\", height=(int)2";
    engine::PadReport open = p;
    open.allowed = std::string(599, 'x') + "ğğ";
    const std::string text =
        wire::ToJson(wire::Validation{{engine::Report::Status::kOk,
                                       "",
                                       "",
                                       0,
                                       {src, sink, open},
                                       {},
                                       {},
                                       {},
                                       {},
                                       true},
                                      {}});
    GPS_CHECK(testing::Contains(
        text,
        "\"pads\":[{\"element\":\"dm\",\"pad\":\"good\",\"caps\":\"image/"
        "jpeg, width=(int)[ 1, 9 ], "
        "height=(int)2\"},{\"element\":\"dm\",\"pad\":\"video_00\","
        "\"identity\":"));
    GPS_CHECK(testing::Contains(text, std::string(599, 'x') + "…\",\"caps\"") &&
              !testing::Contains(text, "taken") &&
              !testing::Contains(text, "allowedStructures"));
  }

  // gps-inspect's caps answer has one shape for both outcomes
  GPS_CHECK_EQ(
      wire::ToJson(
          std::variant<model::ParsedCaps, std::string>{std::string("bad")}),
      std::string(
          "{\"ok\":false,\"error\":\"bad\",\"text\":\"\",\"structures\":[]}"));
  GPS_CHECK_EQ(wire::ToJson(wire::CompatibleFactories{{"a", "b"}}),
               std::string("{\"factories\":[\"a\",\"b\"]}"));
  // the worker protocol: what is written reads back the same
  wire::Request q;
  q.op = wire::Request::Op::kRun;
  q.plan.elements = {
      {"t", "tee", {{"allow-not-linked", "true"}}, {{"src_%u", 2}}},
      {"k", "fakesink", {}, {}}};
  q.plan.links = {{{"t", "src_%u", 1},
                   {"k", "sink"},
                   "video/x-raw, width=(int)8",
                   {{"xpos", "3"}}}};
  q.plan.params = {{"n", "t", "name"}};
  q.values = {{"n", "x\ny"}};
  q.timeout_ms = 700;
  const auto plan = wire::PlanOf(wire::ToJson(q.plan));
  GPS_CHECK(plan && *plan == q.plan);
  GPS_CHECK(!wire::PlanOf("[]") && !wire::PlanOf("not json"));
  auto back = wire::RequestOf(wire::ToJson(q));
  GPS_CHECK(back && back->op == q.op && back->plan == q.plan &&
            back->values == q.values && back->timeout_ms == 700);
  GPS_CHECK(!wire::RequestOf("{\"op\":\"fly\"}") && !wire::RequestOf("{}") &&
            !wire::RequestOf("not json"));

  auto frame = wire::Frame::Of(wire::ResultLine(r));
  engine::Report r2;
  GPS_CHECK(frame && frame->kind() == wire::Frame::Kind::kResult &&
            frame->Read(r2));
  GPS_CHECK_EQ(wire::ToJson(r2), wire::ToJson(r));
  GPS_CHECK(r2.refused.size() == 1 &&
            r2.refused[0].reason == "caps do not match" &&
            (r2.refused[0].sink == model::SinkPadKey{"k", "sink"}));
  GPS_CHECK(r2.missing.size() == 1 &&
            (r2.missing[0] == model::SrcPadKey{"dm", "audio_%u", 0}));

  frame = wire::Frame::Of(
      wire::ResultLine(engine::RunResult{End::kError, "m", "src", 4}));
  engine::RunResult rr;
  GPS_CHECK(frame && frame->Read(rr) && rr.end == End::kError &&
            rr.element == "src" && rr.message == "m" && rr.ms == 4);
  GPS_CHECK(frame && !frame->IsLast());
  frame = wire::Frame::Of(wire::ResultLine(r, true));
  GPS_CHECK(frame && frame->IsLast());
  frame = wire::Frame::Of(wire::LogLine("PLAYING"));
  GPS_CHECK(frame && frame->kind() == wire::Frame::Kind::kLog &&
            frame->text() == "PLAYING" && !frame->Read(rr));
  frame = wire::Frame::Of(wire::ErrorLine("no such element"));
  GPS_CHECK(frame && frame->kind() == wire::Frame::Kind::kError &&
            frame->text() == "no such element");
  GPS_CHECK(!wire::Frame::Of("{\"other\":1}"));
  return gps::testing::Finish("wire_test");
}
