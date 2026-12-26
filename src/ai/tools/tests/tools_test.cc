// tools_test.cc – a client's requests answered, with an engine that answers
// what it is told to.
// SPDX-License-Identifier: MIT
#include "ai/tools/tools.h"

#include <stdlib.h>
#include <sys/poll.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "ai/audit/audit.h"
#include "ai/bridge/bridge.h"
#include "ai/tools/desk.h"
#include "ai/tools/table.h"
#include "ai/transport/transport.h"
#include "doc/conffile/conffile.h"
#include "doc/editrules/editrules.h"
#include "doc/session/session.h"
#include "engine/api/api.h"
#include "engine/api/tests/fake.h"
#include "forge/workshop/workshop.h"
#include "json/json.h"
#include "model/catalog/catalog.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "os/clock/clock.h"
#include "os/files/files.h"
#include "testing/check.h"

namespace ai = gps::ai;
namespace doc = gps::doc;
namespace engine = gps::engine;
namespace forge = gps::forge;
namespace json = gps::json;
namespace model = gps::model;
namespace testing = gps::testing;
using ai::Reply;
using ai::Request;
using testing::Contains;

namespace {

bool Never() { return false; }

struct Run : engine::RunControl {  // plays until it is stopped
  explicit Run(std::shared_ptr<engine::RunObserver> o)
      : observer(std::move(o)) {}
  void Stop() override { stopped = true; }
  bool WaitFor(std::int64_t ms) override {
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
    return stopped;
  }
  engine::RunResult Wait() override {
    engine::MetricsSample s;
    s.elements.resize(1);
    s.elements[0].element = "v_0";
    s.elements[0].output_buffers = 8;
    s.elements[0].processing_ms = 2;
    s.elements[0].lost_buffers = 4;
    observer->Sample(s);
    s.elements[0].output_buffers = 1;  // after the last whole interval
    s.elements[0].processing_ms = -1;
    observer->Sample(s);
    return {engine::RunResult::End::kInterrupted, "", "", 7};
  }
  std::shared_ptr<engine::RunObserver> observer;
  bool stopped = false;
};

struct Deaf : engine::RunObserver {
  void Log(const std::string&) override {}
  void Finished(const engine::RunResult&) override {}
};

struct Folder : gps::os::TempFolder {  // a temporary one
  Folder() : TempFolder("gps-tools") { GPS_CHECK(!path().empty()); }
};

struct Client {
  Folder folder;
  testing::FakeEngine engine;
  doc::Session session{engine, {folder.path() + "/templates"}};
  ai::AuditLog log{folder.path() + "/audit"};
  forge::Workshop workshop{
      engine, {folder.path() + "/plugins", folder.path() + "/sdk"}};
  ai::Server server{
      {session, engine, workshop, folder.path() + "/kit"}, log, "9.9"};

  ai::Server* serves = &server;

  Client() {
    engine.Knows("videotestsrc", "<src", {"pattern", "is-live"});
    engine.Knows("videoconvert", "sink|<src");
    engine.Knows("autovideosink", "sink");
    engine.Knows("fakesink", "sink");
    engine.Knows("tee", "sink|<src_%u?");
    engine.on_run = [](const model::Plan&, const engine::RunOptions& o,
                       std::shared_ptr<engine::RunObserver> observer) {
      GPS_CHECK(o.measure);
      return engine::RunHandle(std::make_unique<Run>(std::move(observer)));
    };
  }

  Reply Ask(const std::string& method, const std::string& params = "{}",
            const ai::Stop& stop = Never) {
    const auto parsed = json::Parse(params);
    GPS_CHECK(parsed);
    return serves->answer({method, parsed ? *parsed : json::Value{},
                           "{\"method\":\"" + method + "\"}"},
                          stop);
  }
  json::Value Result(const std::string& method,
                     const std::string& params = "{}") {
    const Reply r = Ask(method, params);
    GPS_CHECK_EQ(r.code, 0);
    const auto v = json::Parse(r.result);
    GPS_CHECK(v);
    return v ? *v : json::Value{};
  }
  // A tool's text; failed: it must say that it could not.
  std::string Tool(const std::string& name, const std::string& arguments = "{}",
                   bool failed = false, const ai::Stop& stop = Never) {
    const Reply r = Ask(
        "tools/call",
        "{\"name\":\"" + name + "\",\"arguments\":" + arguments + "}", stop);
    const auto v = json::Parse(r.result);
    GPS_CHECK(r.code == 0 && v && v->Find("content") &&
              v->Find("content")->items.size() == 1);
    if (!v || !v->Find("content")) return "";
    const std::string text = v->Find("content")->items[0].Find("text")->text;
    if (v->Find("isError")->boolean != failed) {
      std::printf("   said: %s\n", text.c_str());
    }
    GPS_CHECK_EQ(v->Find("isError")->boolean, failed);
    return text;
  }
  std::string No(const std::string& name, const std::string& arguments = "{}") {
    return Tool(name, arguments, true);
  }
  std::string Edit(const std::string& operations) {
    return Tool("edit_pipeline", "{\"operations\":" + operations + "}");
  }
  std::string NoEdit(const std::string& operations) {
    return No("edit_pipeline", "{\"operations\":" + operations + "}");
  }
};

std::string Recorded(const Client& c) {
  std::ifstream in(c.folder.path() + "/audit/mcp_audit.jsonl");
  return {std::istreambuf_iterator<char>(in), {}};
}

void Protocol() {
  std::puts("-- the protocol");
  Client c;
  for (const auto& [asked, given] :
       {std::pair<std::string, std::string>{"2024-11-05", "2024-11-05"},
        {"2025-03-26", "2025-03-26"},
        {"1999", "2025-06-18"}}) {
    GPS_CHECK_EQ(
        c.Result("initialize", "{\"protocolVersion\":\"" + asked + "\"}")
            .Find("protocolVersion")
            ->text,
        given);
  }
  const auto hello = c.Result(
      "initialize", "{\"clientInfo\":{\"name\":\"me\",\"version\":\"2\"}}");
  GPS_CHECK(hello.Find("serverInfo")->Find("name")->text == "gps-mcp" &&
            hello.Find("serverInfo")->Find("version")->text == "9.9");
  GPS_CHECK(hello.Find("capabilities")->members.size() == 3);
  const std::string manual = c.Tool("get_studio_manual"),
                    told = hello.Find("instructions")->text;
  GPS_CHECK(Contains(told, "get_studio_manual") && manual.rfind(told, 0) == 0);
  GPS_CHECK(told.size() < 2400);  // every session carries it: keep it short
  GPS_CHECK_EQ(c.Ask("nothing").code, -32601);

  std::puts("-- the manual names every operation");
  for (const auto& o : ai::Operations()) {
    GPS_CHECK(Contains(manual, "| `" + o.name + "` |"));
  }
  GPS_CHECK(Contains(manual,
                     "| `remove_element` | `element`; optional `autoHeal` |"));

  std::puts("-- its example works");
  const size_t from = manual.find("```json\n") + 8;
  const std::string edited = c.Tool(
      "edit_pipeline", manual.substr(from, manual.find("```", from) - from));
  GPS_CHECK(
      Contains(edited,
               "{\"ok\":true,\"created\":[\"videotestsrc_0\",\"videoconvert_"
               "1\",\"autovideosink_2\"],\"graph\":{"));

  std::puts("-- resources and prompts");
  const auto resources = c.Result("resources/list"),
             prompts = c.Result("prompts/list");
  for (const auto& r : resources.Find("resources")->items) {
    const auto one =
        c.Result("resources/read", "{\"uri\":\"" + r.Find("uri")->text + "\"}")
            .Find("contents")
            ->items[0];
    GPS_CHECK(one.Find("mimeType")->text == r.Find("mimeType")->text &&
              one.Find("uri")->text == r.Find("uri")->text &&
              !one.Find("text")->text.empty());
  }
  GPS_CHECK_EQ(
      std::string(c.Result("resources/read",
                           R"({"uri":"gps://workspace/active-pipeline"})")
                      .Find("contents")
                      ->items[0]
                      .Find("text")
                      ->text),
      c.Tool("get_pipeline_state"));
  GPS_CHECK(c.Ask("resources/read", R"({"uri":"gps://x"})").code == -32602 &&
            c.Ask("resources/read").code == -32602);
  for (const auto& p : prompts.Find("prompts")->items) {
    for (const auto& a : p.Find("arguments")->items) {
      const auto one = c.Result(
          "prompts/get", "{\"name\":\"" + p.Find("name")->text +
                             "\",\"arguments\":{\"" + a.Find("name")->text +
                             "\":\"count cars\"}}");
      GPS_CHECK(Contains(
          one.Find("messages")->items[0].Find("content")->Find("text")->text,
          "count cars"));
    }
  }
  GPS_CHECK(resources.Find("resources")->items.size() == 7 &&
            prompts.Find("prompts")->items.size() == 3);
  GPS_CHECK(c.Ask("prompts/get", R"({"name":"x"})").code == -32602 &&
            c.Ask("prompts/get", R"({"name":"architect_pipeline"})").code == 0);

  std::puts("-- the list of tools");
  const auto list = c.Result("tools/list");
  for (const auto& t : list.Find("tools")->items) {
    GPS_CHECK(t.Find("inputSchema")->Find("type")->text == "object" &&
              t.Find("inputSchema")->Find("properties")->type ==
                  json::Value::Type::kObject);
    const std::string& name = t.Find("name")->text;
    const bool reads =
        name.rfind("get_", 0) == 0 || name.rfind("list_", 0) == 0 ||
        name.rfind("inspect_", 0) == 0 || name == "search_elements" ||
        name == "generate_host_integration_prompt" ||
        name == "analyze_custom_plugin" || name == "try_custom_plugin";
    GPS_CHECK_EQ(t.Find("annotations") != nullptr, reads);
    if (name != "edit_pipeline") continue;
    const auto& fields = t.Find("inputSchema")
                             ->Find("properties")
                             ->Find("operations")
                             ->Find("items")
                             ->Find("properties")
                             ->members;
    GPS_CHECK_EQ(fields.size(), size_t{20});
    for (const auto& [field, schema] : fields) {
      GPS_CHECK(!schema.Find("description")->text.empty());
      GPS_CHECK(field != "x" && field != "alias");
      if (field == "op") {
        GPS_CHECK_EQ(schema.Find("enum")->items.size(),
                     ai::Operations().size());
      }
      if (field == "value") {
        GPS_CHECK_EQ(schema.Find("type")->items.size(), size_t{4});
      }
      if (field == "srcPad") {
        GPS_CHECK(Contains(schema.Find("description")->text, "connect: ") &&
                  Contains(schema.Find("description")->text,
                           "disconnect, set_link_caps, set_sink_pad_props: "));
      }
    }
  }

  std::puts("-- what is recorded, and under which name");
  const std::string log = Recorded(c);
  GPS_CHECK(Contains(
      log,
      "\"clientName\":\"me\",\"clientVersion\":\"2\",\"mode\":\"headless\","
      "\"method\":\"tools/call\",\"toolOrResource\":\"get_studio_manual\""));
  GPS_CHECK(Contains(log, "\"toolOrResource\":\"gps://x\"") &&
            Contains(log, "\"errorSummary\":\"Unknown resource: gps://x\"") &&
            Contains(log, "prompts/get"));
  GPS_CHECK(!Contains(log, "tools/list") && !Contains(log, "\"nothing\""));
}

void Arguments() {
  std::puts("-- wrong calls");
  Client c;
  GPS_CHECK_EQ(c.No("nope"), std::string("Unknown tool: nope"));
  GPS_CHECK_EQ(c.No("inspect_element"),
               std::string("inspect_element: factory is missing"));
  GPS_CHECK_EQ(c.No("inspect_element", R"({"factory":null})"),
               std::string("inspect_element: factory is missing"));
  GPS_CHECK_EQ(c.No("inspect_element", R"({"factory":["a"]})"),
               std::string("inspect_element: factory must be text"));
  GPS_CHECK_EQ(
      c.No("inspect_element", R"({"name":"a"})"),
      std::string("inspect_element: unknown field \"name\"; it takes factory"));
  GPS_CHECK_EQ(
      c.No("validate_pipeline", R"({"a":1})"),
      std::string("validate_pipeline: unknown field \"a\"; it takes none"));
  GPS_CHECK_EQ(c.No("validate_pipeline", "[]"),
               std::string("validate_pipeline: arguments must be an object"));
  GPS_CHECK_EQ(
      c.No("search_elements", R"({"role":"mixer"})"),
      std::string("search_elements: role must be one of source, filter, sink"));
  GPS_CHECK_EQ(c.No("search_elements", R"({"limit":"5"})"),
               std::string("search_elements: limit must be a number"));
  GPS_CHECK_EQ(c.No("save_pipeline", R"({"overwrite":1})"),
               std::string("save_pipeline: overwrite must be true or false"));
  GPS_CHECK_EQ(
      c.No("edit_pipeline", R"({"operations":{}})"),
      std::string("edit_pipeline: operations must be a list of objects"));
  GPS_CHECK_EQ(c.No("edit_pipeline", R"({"operations":[]})"),
               std::string("edit_pipeline: operations is empty"));
  GPS_CHECK(c.Result("tools/call", R"({"name":"get_pipeline_state"})")
                .Find("isError")
                ->boolean == false);  // no arguments at all

  std::puts("-- wrong operations: the document stays as it was");
  GPS_CHECK_EQ(c.NoEdit("[3]"),
               std::string("edit_pipeline: op[0] is no object"));
  GPS_CHECK(Contains(c.NoEdit("[{}]"),
                     "op[0] has no op; there are clear, add_element, "));
  GPS_CHECK(Contains(c.NoEdit(R"([{"op":"auto_align"},{"op":"move"}])"),
                     "op[1] unknown operation \"move\"; there are clear"));
  const std::string before = c.Tool("get_pipeline_state");
  for (
      const auto& [op, why] :
      {std::pair<std::string, std::string>{
           R"({"op":"connect","source":"a","sink":"b"})",
           "connect: unknown field \"source\"; it takes src, sink, srcPad, "
           "sinkPad, caps"},
       {R"({"op":"connect","src":"a"})", "connect: sink is missing"},
       {R"({"op":"connect","src":"a","sink":"nothing"})",
        "connect: there is no element named nothing"},
       {R"({"op":"add_element"})", "add_element: factory is missing"},
       {R"({"op":"add_element","factory":"nosuch"})",
        "add_element: factory nosuch was not found"},
       {R"({"op":"add_element","factory":"tee","props":{"a":[]}})",
        "add_element: props must be an object with a text"},
       {R"({"op":"add_element","factory":"videotestsrc","props":{"pattern":null}})",
        "add_element: props must be an object with a text"},
       {R"({"op":"set_property","element":"a","property":"pattern"})",
        "set_property: value is missing; null is the property's default"},
       {R"({"op":"set_property","element":"a","value":1})",
        "set_property: give either"},
       {R"({"op":"set_property","element":"a","property":"pattern","value":1,"properties":{}})",
        "set_property: give either"},
       {R"({"op":"set_property","element":"a","property":"speed","value":1})",
        "set_property: videotestsrc_0 (videotestsrc) has no property speed"},
       {R"({"op":"remove_element","element":"a","autoHeal":"yes"})",
        "remove_element: autoHeal must be true or false"},
       {R"({"op":"expose_param","name":"p","element":"b","property":"pattern"})",
        "expose_param: there is no element named b"},
       {R"({"op":"set_link_caps","src":"a","caps":"video/x-raw"})",
        "set_link_caps: videotestsrc_0 has no linked src pad"},
       {R"({"op":"disconnect","src":"a"})",
        "disconnect: videotestsrc_0 has no linked src pad"},
       {R"({"op":"add_gst_launch","description":"x"})",
        "add_gst_launch: fake"}}) {
    const std::string said =
        c.NoEdit(R"([{"op":"add_element","factory":"videotestsrc","id":"a"},)" +
                 op + "]");
    if (!Contains(said, "edit_pipeline: op[1] " + why)) {
      std::printf("   said: %s\n", said.c_str());
    }
    GPS_CHECK(Contains(said, "edit_pipeline: op[1] " + why));
  }
  GPS_CHECK_EQ(c.Tool("get_pipeline_state"), before);
}

void Document() {
  std::puts("-- a document is made");
  Client c;
  GPS_CHECK_EQ(
      c.Tool("get_pipeline_state"),
      std::string(
          R"({"graph":{"name":"pipeline","elements":[],"links":[],"exposed":[],"templates":[]},"path":"","modified":false,"validation":null})"));
  GPS_CHECK_EQ(
      c.Tool("validate_pipeline"),
      std::string(
          R"({"status":"empty","message":"Pipeline is empty","complete":false,"diagnostics":[],"pads":[]})"));
  GPS_CHECK_EQ(
      c.No("probe_pipeline_metrics"),
      std::string("probe_pipeline_metrics: Cannot probe empty pipeline"));
  std::string said = c.Edit(
      R"([{"op":"add_element","factory":"videotestsrc","id":"src","x":1,"y":2,
        "props":{"pattern":18,"is-live":true}},{"op":"add_element","factory":"tee","alias":"t","id":null},{"op":"add_element","factory":"fakesink","id":"one"},
        {"op":"add_element","factory":"fakesink","id":"gone"},{"op":"connect","src":"src","sink":"t","srcPad":"src","sinkPad":"sink"},
        {"op":"connect","src":"t","sink":"one","caps":"video/x-raw"},{"op":"remove_element","element":"gone"}])");
  GPS_CHECK(Contains(
      said, R"("created":["videotestsrc_0","tee_1","fakesink_2"],"graph")"));
  GPS_CHECK(Contains(said, R"("props":{"is-live":"true","pattern":"18"})") &&
            Contains(said, R"("requestSrc":{"src_%u":1})"));
  GPS_CHECK(Contains(
      said,
      R"({"srcElement":"tee_1","srcPad":"src_%u#0","sinkElement":"fakesink_2","sinkPad":"sink","caps":"video/x-raw","sinkPadProps":{}})"));

  std::puts("-- the other operations");
  said = c.Edit(
      R"([{"op":"set_property","element":"videotestsrc_0","property":"pattern","value":null},
        {"op":"set_property","element":"videotestsrc_0","properties":{"is-live":false}},{"op":"set_link_caps","src":"tee_1","caps":""},
        {"op":"expose_param","name":"p","element":"videotestsrc_0","property":"pattern"},{"op":"disconnect","src":"videotestsrc_0"}])");
  GPS_CHECK(Contains(said, R"("props":{"is-live":"false"})") &&
            !Contains(said, "video/x-raw") &&
            Contains(said, R"("exposed":[{"name":"p")"));
  GPS_CHECK(!Contains(said, R"("srcElement":"videotestsrc_0")"));

  std::puts("-- add_gst_launch: in its turn, so what follows can use it");
  c.engine.on_import = [](const std::string& text)
      -> std::variant<model::Imported, std::string> {
    GPS_CHECK_EQ(text, std::string("videotestsrc ! fakesink"));
    model::Imported i;
    i.plan.elements = {{"a", "videotestsrc", {}, {}},
                       {"b", "fakesink", {}, {}}};
    i.plan.links = {{{"a", "src", -1}, {"b", "sink"}, "", {}}};
    i.warnings = {"careful"};
    return i;
  };
  said = c.Edit(
      R"([{"op":"add_gst_launch","description":"videotestsrc ! fakesink"},{"op":"set_property","element":"videotestsrc_4","property":"pattern","value":"ball"}])");
  GPS_CHECK(
      Contains(
          said,
          R"("created":["videotestsrc_4","fakesink_5"],"warnings":["careful"],"graph")") &&
      Contains(said, "\"ball\""));
  GPS_CHECK(Contains(
      c.NoEdit(
          R"([{"op":"add_gst_launch","description":"videotestsrc ! fakesink"},{"op":"disconnect","src":"none"}])"),
      "op[1] disconnect"));
  GPS_CHECK_EQ(c.session.graph().elements().size(), size_t{5});

  std::puts("-- validation, forgotten after a change");
  c.engine.on_validate = [](const model::Plan&, const engine::CancelToken&) {
    engine::Report r;
    r.status = engine::Report::Status::kError;
    r.message = "bad";
    return r;
  };
  said = c.Tool("validate_pipeline");
  GPS_CHECK(Contains(said, R"({"status":"error","message":"bad",)") &&
            Contains(said, R"("mend":null,"left":["tee_1","fakesink_2"]})"));
  GPS_CHECK(
      Contains(c.Tool("get_pipeline_state"), "\"validation\":" + said + "}"));

  const auto bad = c.engine.on_validate;
  std::puts("-- good so far, and not finished: it says so in words");
  c.engine.on_validate = [](const model::Plan&, const engine::CancelToken&) {
    engine::Report r;
    engine::PadReport open;
    open.element = "tee_1";
    open.identity = "src_%u#1";
    open.is_src = open.temporary_end = true;
    r.pads = {open};
    return r;
  };
  GPS_CHECK(Contains(c.Tool("validate_pipeline"),
                     R"("message":"Not finished: tee_1.src_%u#1 goes nowhere, )"
                     "and a run is refused until it is linked.\""));
  std::puts("-- a cure that is known comes as operations, and they are taken");
  c.engine.on_validate = [](const model::Plan&, const engine::CancelToken&) {
    engine::Report r;
    r.status = engine::Report::Status::kError;
    r.message = "A queue is missing.";
    r.diagnostics = {{"tee_1", "src_%u#0", r.message, true, {"videoconvert"}}};
    return r;
  };
  said = c.Tool("validate_pipeline");
  const std::string mend =
      R"([{"op":"add_after","factory":"videoconvert","element":"tee_1","srcPad":"src_%u#0"}])";
  GPS_CHECK(Contains(said, "\"mend\":" + mend));
  GPS_CHECK(Contains(c.Edit(mend), R"("created":["videoconvert_)"));
  c.Edit(R"([{"op":"remove_element","element":"tee_1","autoHeal":false}])");
  GPS_CHECK(Contains(c.Tool("get_pipeline_state"), "\"validation\":null}"));
  c.engine.on_validate = bad;

  std::puts(
      "-- measuring: it ends when the time is up, or when nobody waits for it");
  auto took = [&](const std::string& arguments, const ai::Stop& stop) {
    const gps::os::Moment began = gps::os::Now();
    const std::string said =
        c.Tool("probe_pipeline_metrics", arguments, false, stop);
    GPS_CHECK(
        said.rfind(
            R"({"status":"interrupted","message":"","ms":7,"elements":[{"element":"v_0","ageMs":null)",
            0) == 0 &&
        Contains(said, "\"processingMs\":2") &&
        Contains(said, "\"lostBuffers\":8") &&
        Contains(said, "\"explanation\":null") &&
        Contains(said, "\"outputBuffers\":9"));
    return gps::os::MsSince(began);
  };
  double ms = took(R"({"durationMs":1})", Never);
  GPS_CHECK(ms >= 200 && ms < 1000);
  ms = took(R"({"durationMs":99999})", [] { return true; });
  GPS_CHECK(ms < 200);

  std::puts("-- a media file: taken apart, then each stream is read");
  const std::string movie = c.folder.path() + "/a.mp4",
                    arguments = "{\"path\":\"" + movie + "\"}";
  GPS_CHECK(Contains(c.No("inspect_media", arguments),
                     "inspect_media: cannot read " + movie));
  std::ofstream(movie) << "12345";
  GPS_CHECK_EQ(c.No("inspect_media", arguments),
               "inspect_media: " + movie + ": bad");
  c.engine.on_validate = [&](const model::Plan& plan,
                             const engine::CancelToken&) {
    GPS_CHECK(plan.elements.size() == 2 &&
              plan.elements[0].props.at("location") == movie);
    engine::Report r;
    for (const char* pad : {"sink", "src_%u#0", "src_%u#1"}) {
      engine::PadReport p;
      p.element = "streams";
      p.identity = pad;
      p.is_src = p.identity != "sink";
      p.caps = p.identity + "!";
      r.pads.push_back(p);
    }
    return r;
  };
  c.engine.on_run = [](const model::Plan& plan, const engine::RunOptions&,
                       std::shared_ptr<engine::RunObserver> observer) {
    GPS_CHECK(plan.elements.size() == 4 && plan.links.size() == 3 &&
              model::DisplayName(plan.links[2].src) == "streams.src_%u#1" &&
              plan.links[2].sink.element == "end1");
    engine::MetricsSample s;
    s.elements.resize(4);
    s.elements[2].input_buffers = 7;
    observer->Sample(s);
    observer->Sample(s);
    return engine::RunHandle(std::make_unique<Run>(std::make_shared<Deaf>()));
  };
  GPS_CHECK_EQ(
      c.Tool("inspect_media", arguments, false, [] { return true; }),
      "{\"path\":\"" + movie +
          "\",\"bytes\":5,\"status\":\"interrupted\",\"message\":\"\",\"ms\":7,"
          "\"streams\":[{\"caps\":\"src_%u#0!\",\"buffers\":14},{\"caps\":"
          "\"src_%u#1!\",\"buffers\":0}]}");

  std::puts("-- saving and opening");
  const std::string file = c.folder.path() + "/a.conf";
  GPS_CHECK_EQ(c.No("save_pipeline"),
               std::string("save_pipeline: name the file"));
  GPS_CHECK(Contains(c.No("open_pipeline", "{\"path\":\"" + file + "\"}"),
                     "not saved"));
  GPS_CHECK_EQ(c.Tool("save_pipeline", "{\"path\":\"" + file + "\"}"),
               "{\"path\":\"" + file + "\"}");
  GPS_CHECK_EQ(c.Tool("save_pipeline"), "{\"path\":\"" + file + "\"}");
  const std::string second = c.folder.path() + "/b.conf";
  std::ofstream(second) << "x";
  GPS_CHECK(Contains(c.No("save_pipeline", "{\"path\":\"" + second + "\"}"),
                     "already"));
  c.Tool("save_pipeline", "{\"path\":\"" + second + "\",\"overwrite\":true}");
  GPS_CHECK(Contains(
      c.No("save_pipeline",
           "{\"path\":\"" + c.folder.path() + "/.bashrc\",\"overwrite\":true}"),
      "ends with .conf"));
  const std::string opened =
      c.Tool("open_pipeline", "{\"path\":\"" + file + "\"}");
  GPS_CHECK(
      opened.rfind("{\"path\":\"" + file + "\",\"modified\":false,\"graph\":{",
                   0) == 0 &&
      Contains(opened, "fakesink_5"));

  std::puts("-- the file changed by the user meanwhile");
  {
    const std::string was = *gps::os::ReadFile(file);
    std::ofstream(file) << "[gstpipestudio]\nversion=1\n\n[element:mine]\n"
                           "factory=queue\n";
    const std::string now = c.Tool("get_pipeline_state");
    GPS_CHECK(Contains(now, "this is what it holds now") &&
              Contains(now, "\"mine\""));
    c.Edit(R"([{"op":"add_element","factory":"tee"}])");
    std::ofstream(file) << was;
    GPS_CHECK(Contains(c.Tool("get_pipeline_state"), "ask the user"));
    GPS_CHECK(Contains(c.No("save_pipeline"), "another program changed"));
    c.Tool("save_pipeline", R"({"overwrite":true})");
  }

  std::puts("-- clear, then the names begin again");
  GPS_CHECK(Contains(
      c.Edit(
          R"([{"op":"add_element","factory":"tee","id":"t"},{"op":"clear"},{"op":"add_element","factory":"tee"}])"),
      R"("created":["tee_0"])"));
  GPS_CHECK(Contains(
      c.NoEdit(
          R"([{"op":"add_element","factory":"tee","id":"t"},{"op":"clear"},{"op":"connect","src":"t","sink":"t"}])"),
      "no element named t"));

  std::puts("-- nobody waits: the next operation is not begun");
  int asked = 0;
  GPS_CHECK(Contains(c.Tool("edit_pipeline",
                            R"({"operations":[{"op":"clear"},{"op":"clear"}]})",
                            true, [&] { return ++asked > 1; }),
                     "cancelled"));
  GPS_CHECK_EQ(c.session.graph().elements().size(), size_t{1});
}

void elements() {
  std::puts(
      "-- a custom element: defined, read, written, not built without the "
      "tools");
  Client c;
  const std::string guide =
      c.Tool("get_studio_manual", R"({"topic":"element-sdk"})");
  const std::string code_guide =
      c.Tool("get_studio_manual", R"({"topic":"element-code"})");
  const std::string language =
      c.Tool("get_studio_manual", R"({"topic":"element-language"})");
  const size_t from = guide.find("```json\n") + 8;
  const std::string spec = guide.substr(
      from, guide.find("```", from) - from);  // the guide's own example
  GPS_CHECK(Contains(c.No("get_studio_manual", R"({"topic":"x"})"),
                     "topic must be one of driver-manual, element-sdk, "
                     "element-language, element-code, runtime-sdk"));
  GPS_CHECK(Contains(c.Tool("get_studio_manual", R"({"topic":"runtime-sdk"})"),
                     "Pipeline::open("));
  GPS_CHECK_EQ(c.Tool("list_custom_plugins"), std::string(R"({"plugins":[]})"));
  const std::string made = c.Tool("scaffold_custom_plugin",
                                  "{\"spec\":" + spec + "}"),
                    folder = c.folder.path() + "/plugins/tint";
  GPS_CHECK(
      Contains(made, R"("status":"ok","message":"","id":"tint","folder":")" +
                         folder + R"(","source":")" + folder + "/tint.cpp\""));
  GPS_CHECK(Contains(
      c.Tool("list_custom_plugins"),
      R"({"id":"tint","longName":"Tint","state":"needs-build","installed":"no")"));
  const auto code =
      json::Parse(c.Tool("get_custom_plugin_code", R"({"id":"tint"})"));
  const std::string source = code->Find("code")->text;
  GPS_CHECK(
      code->Find("path")->text == folder + "/tint.cpp" &&
      Contains(source, "GstFlowReturn filterInPlace(VideoFrame& frame)") &&
      Contains(source, "prop_amount_"));
  GPS_CHECK(
      Contains(code_guide, "prop_amount_") &&
      Contains(code_guide, "GstFlowReturn filterInPlace(VideoFrame& frame)"));

  std::string mine = source;
  mine.replace(mine.find("// gps:hole helpers\n"), 20,
               "// gps:hole helpers\n// mine\n");
  const std::string changed =
      "{\"id\":\"tint\",\"source\":\"" + json::Escape(mine) + "\"}";
  GPS_CHECK(
      Contains(c.Tool("update_custom_plugin_code", changed), R"("id":"tint")"));
  std::string more = spec;
  more.replace(more.find("\"amount\""), 8, "\"strength\"");
  c.Tool("scaffold_custom_plugin",
         "{\"spec\":\"" + json::Escape(more) +
             "\"}");  // again, and as a text: the definition changes, the code
                      // stays
  const std::string now = c.Tool("get_custom_plugin_code", R"({"id":"tint"})");
  GPS_CHECK(Contains(now, "// mine") && Contains(now, "prop_strength_") &&
            !Contains(now, "prop_amount_"));

  std::puts("-- a custom element's work: a script, blocks, a hole, a check");
  GPS_CHECK(Contains(language, "| `AudioFilter` | `on samples(a):` |") &&
            Contains(language, "`s.value`") &&
            Contains(language, "| `Source` | `on buffer(b):` |") &&
            Contains(guide, "set_custom_plugin_script"));
  const std::string script =
      "on frame(f):\n    for p in f.pixels():\n        p.r = clamp(p.r + "
      "strength, 0, 255)\n";
  GPS_CHECK(Contains(
      c.Tool("set_custom_plugin_script",
             "{\"id\":\"tint\",\"script\":\"" + json::Escape(script) + "\"}"),
      R"("status":"ok")"));
  const auto read =
      json::Parse(c.Tool("get_custom_plugin_script", R"({"id":"tint"})"));
  GPS_CHECK(read && read->Find("language")->text == "script" &&
            read->Find("script")->text == script);
  GPS_CHECK(Contains(
      c.No("set_custom_plugin_script",
           R"({"id":"tint","script":"on frame(f):\n    n = amount\n"})"),
      "there is no name `amount`"));
  const std::string blocks =
      c.Tool("get_custom_plugin_blocks", R"({"id":"tint"})");
  GPS_CHECK(Contains(blocks, R"("block":"for")") &&
            Contains(blocks, R"("palette":[)"));
  GPS_CHECK(Contains(
      c.Tool(
          "set_custom_plugin_blocks",
          R"({"id":"tint","blocks":{"hooks":[{"block":"hook","name":"frame","param":"f","body":[{"block":"pass","note":"from blocks"}]}]}})"),
      R"("status":"ok")"));
  const auto from_blocks =
      json::Parse(c.Tool("get_custom_plugin_script", R"({"id":"tint"})"));
  GPS_CHECK(from_blocks && from_blocks->Find("script")->text ==
                               "on frame(f):\n    pass  # from blocks\n");
  GPS_CHECK(Contains(
      c.No("set_custom_plugin_blocks", R"({"id":"tint","blocks":"{"})"),
      "The blocks are not a script: the blocks are not JSON"));
  GPS_CHECK(Contains(c.Tool("get_custom_plugin_parts", R"({"id":"tint"})"),
                     R"("name":"work","kind":"hole")"));
  GPS_CHECK(
      Contains(c.Tool("set_custom_plugin_hole",
                      R"({"id":"tint","hole":"helpers","text":"// mine2\n"})"),
               R"("id":"tint")"));
  GPS_CHECK(Contains(c.Tool("get_custom_plugin_code", R"({"id":"tint"})"),
                     "// mine2"));
  GPS_CHECK(Contains(c.No("set_custom_plugin_hole",
                          R"({"id":"tint","hole":"class","text":""})"),
                     "the part class is frozen"));
  GPS_CHECK(Contains(c.No("analyze_custom_plugin", R"({"id":"tint"})"),
                     "GpsElementSdkConfig.cmake was not found"));

  GPS_CHECK_EQ(
      c.No(
          "scaffold_custom_plugin",
          R"({"spec":{"id":"x","longName":"X","ports":[{"name":"sink"}],"properties":[{"name":"a","defaultValue":"1"}]}})"),
      std::string("scaffold_custom_plugin: unknown key in the element "
                  "definition: defaultValue"));
  GPS_CHECK_EQ(
      c.No("scaffold_custom_plugin",
           R"({"spec":{"id":"tee","longName":"X","ports":[{"name":"sink"}]}})"),
      std::string(
          "scaffold_custom_plugin: The factory ID tee is already in use."));
  GPS_CHECK_EQ(
      c.No("scaffold_custom_plugin", R"({"spec":"{"})"),
      std::string(
          "scaffold_custom_plugin: The element definition is not valid JSON."));
  GPS_CHECK_EQ(c.No("scaffold_custom_plugin", R"({"spec":[]})"),
               std::string("scaffold_custom_plugin: spec must be an object"));
  for (const char* tool :
       {"get_custom_plugin_code", "update_custom_plugin_code",
        "build_custom_plugin", "get_custom_plugin_parts",
        "get_custom_plugin_script", "get_custom_plugin_blocks",
        "try_custom_plugin"}) {
    GPS_CHECK(
        Contains(c.No(tool, std::string(R"({"id":"none")") +
                                (tool[0] == 'u' ? R"(,"source":""})" : "}")),
                 "There is no plugin none."));
  }
  GPS_CHECK(Contains(c.No("build_custom_plugin", R"({"id":"tint"})"),
                     "GpsElementSdkConfig.cmake was not found"));

  std::puts("-- a package: what is asked before it is made");
  GPS_CHECK_EQ(
      c.No("export_pipeline_so", R"({"moduleName":"m","outputDir":"out"})"),
      std::string("export_pipeline_so: outputDir out is not a full path; it "
                  "must start with /"));
  GPS_CHECK_EQ(
      c.No("export_pipeline_so", R"({"moduleName":"m","outputDir":"/out"})"),
      std::string("export_pipeline_so: Cannot export an empty pipeline."));
  c.Edit(
      R"([{"op":"add_element","factory":"videotestsrc","id":"a"},{"op":"add_element","factory":"fakesink","id":"b"},{"op":"connect","src":"a","sink":"b"}])");
  GPS_CHECK(Contains(
      c.No("export_pipeline_so", R"({"moduleName":"M","outputDir":"/out"})"),
      "must start with a lowercase letter"));
  GPS_CHECK(Contains(
      c.No("export_pipeline_so", R"({"moduleName":"m","outputDir":"/out"})"),
      "The package kit was not found."));
  const std::string text = c.Tool(
      "generate_host_integration_prompt",
      R"({"moduleName":"m","targetAudience":"Ayşe","extraNotes":"Soon."})");
  GPS_CHECK(Contains(text, "**For:** Ayşe\n\n# m — Compiled") &&
            Contains(text, "Pipeline::open(\"./libm.so\"") &&
            Contains(text, "python/example_host.py") &&
            Contains(text, "## Notes\n\nSoon.\n"));
  GPS_CHECK(Contains(
      c.No("generate_host_integration_prompt", R"({"moduleName":"gstm"})"),
      "must not start with"));
}

void SinkPads() {
  std::puts("-- properties of a sink pad");
  Client c;
  for (const char* p : {"xpos", "ypos"}) {
    model::PropertyInfo property;
    property.name = p;
    property.writable = true;
    c.engine.known["fakesink"].pad_templates[0].pad_properties.push_back(
        property);
  }
  c.Edit(
      R"([{"op":"add_element","factory":"videotestsrc","id":"a"},{"op":"add_element","factory":"fakesink","id":"b"}])");
  GPS_CHECK(Contains(
      c.Edit(
          R"([{"op":"connect","src":"videotestsrc_0","sink":"fakesink_1","sinkPadProps":{"xpos":640,"alpha":null}}])"),
      R"("sinkPadProps":{"xpos":"640"})"));
  GPS_CHECK(Contains(
      c.Edit(
          R"([{"op":"set_sink_pad_props","src":"videotestsrc_0","sinkPadProps":{"xpos":null,"ypos":"5"}}])"),
      R"("sinkPadProps":{"ypos":"5"})"));
  GPS_CHECK(Contains(
      c.NoEdit(
          R"([{"op":"set_property","element":"fakesink_1","property":"sink_1::xpos","value":3}])"),
      R"(give it as sinkPadProps {"xpos": ..} to connect)"));
  GPS_CHECK(Contains(
      c.NoEdit(
          R"([{"op":"add_element","factory":"fakesink","props":{"sink_1::xpos":3}}])"),
      "op[0] add_element: sink_1::xpos is a property of a pad"));
}

void Templates() {
  std::puts("-- templates: saved, listed, looked at, used");
  Client c;
  GPS_CHECK_EQ(c.Tool("list_templates"), std::string(R"({"templates":[]})"));
  GPS_CHECK_EQ(c.No("save_template", R"({"name":"cam"})"),
               std::string("save_template: there is nothing in the document"));
  c.Edit(
      R"([{"op":"add_element","factory":"videotestsrc","id":"a"},{"op":"add_element","factory":"videoconvert","id":"b"},
               {"op":"connect","src":"a","sink":"b"},{"op":"expose_param","name":"pattern","element":"a","property":"pattern"}])");
  GPS_CHECK_EQ(c.Tool("save_template", R"({"name":"cam"})"),
               std::string(R"({"ok":true,"name":"cam"})"));
  GPS_CHECK(Contains(c.No("save_template", R"({"name":"cam"})"),
                     "there is a template at"));
  c.Tool("save_template", R"({"name":"cam","overwrite":true})");
  GPS_CHECK(Contains(
      c.Tool("list_templates"),
      R"({"name":"cam","path":")" + c.folder.path() +
          R"(/templates/cam.conf","elements":["videotestsrc","videoconvert"],"parameters":["pattern"]})"));
  const std::string seen = c.Tool("inspect_template", R"({"template":"cam"})");
  GPS_CHECK(
      Contains(seen,
               R"("pads":[{"name":"videoconvert_1.src","direction":"src",)") &&
      Contains(seen, R"({"name":"pattern","sets":"videotestsrc_0.pattern"})"));
  GPS_CHECK(Contains(c.No("inspect_template", R"({"template":"x"})"),
                     "template x: not found in"));

  const std::string made = c.Edit(
      R"([{"op":"clear"},{"op":"add_template","template":"cam","id":"one","props":{"pattern":"ball"}},
        {"op":"add_template","template":"cam","id":"two"},{"op":"remove_element","element":"two"},{"op":"add_element","factory":"fakesink","id":"k"},
        {"op":"connect","src":"one","sink":"k"}])");
  GPS_CHECK(
      Contains(made, R"("created":["cam_0","fakesink_2"])") &&
      Contains(
          made,
          R"({"id":"cam_0","template":"cam","parameters":{"pattern":"ball"}})"));
  GPS_CHECK(Contains(
      made,
      R"("srcElement":"cam_0","srcPad":"videoconvert_1.src","sinkElement":"fakesink_2")"));
  GPS_CHECK(Contains(
      c.NoEdit(R"([{"op":"add_template","template":"cam","props":{"x":1}}])"),
      "op[0] add_template: template cam has no parameter x; it has pattern"));
  GPS_CHECK(Contains(
      c.Edit(
          R"([{"op":"set_property","element":"cam_0","property":"pattern","value":"snow"}])"),
      R"("pattern":"snow")"));
  std::ofstream(c.folder.path() + "/templates/bad.conf") << "x";
  GPS_CHECK(Contains(c.Tool("list_templates"), R"({"name":"bad",)") &&
            Contains(c.Tool("list_templates"), R"("error":")"));
}

void Catalog() {
  std::puts("-- searching");
  Client c;
  c.engine.known.clear();
  auto knows = [&](const std::string& name, const std::string& klass,
                   const std::string& caps = "") {
    c.engine.Knows(name, "sink|<src");
    auto& info = c.engine.known[name];
    info.entry.klass = klass;
    info.pad_templates[0].caps = caps;
  };
  for (const char* name : {"testsrcbin", "nvtestsrc", "testsrc"}) {
    knows(name, "Source/Video");
  }
  knows("other", "Makes a TestSrc");
  knows("gpu", "Filter", "video/x-raw(memory:NVMM)");
  c.engine.known["testsrc"].entry.is_source = true;
  c.engine.known["nvtestsrc"].entry.is_sink = true;
  auto found = [&](const std::string& arguments) {
    const auto v = json::Parse(c.Tool("search_elements", arguments));
    std::string names;
    for (const auto& e : v->Find("elements")->items) {
      names += e.Find("factory")->text + " ";
    }
    return names + v->Find("total")->text;
  };
  GPS_CHECK_EQ(found(R"({"query":"TestSrc"})"),
               std::string("testsrc testsrcbin nvtestsrc other 4"));
  GPS_CHECK_EQ(found(R"({"query":"testsrc","limit":1})"),
               std::string("testsrc 4"));
  GPS_CHECK_EQ(found(R"({"query":"nothing"})"), std::string("0"));
  GPS_CHECK_EQ(found(R"({"query":"TEST.src-bin"})"),
               std::string("testsrcbin 1"));
  GPS_CHECK_EQ(found(R"({"role":"source"})"), std::string("testsrc 1"));
  GPS_CHECK_EQ(found(R"({"role":"sink"})"), std::string("nvtestsrc 1"));
  GPS_CHECK_EQ(found(R"({"role":"filter","query":"o"})"),
               std::string("other testsrcbin 2"));
  GPS_CHECK_EQ(found(R"({"caps":"memory:nvmm"})"), std::string("gpu 1"));
  GPS_CHECK_EQ(found("{}"),
               std::string("gpu nvtestsrc other testsrc testsrcbin 5"));
  GPS_CHECK(Contains(c.Tool("search_elements", R"({"query":"no such thing"})"),
                     R"("total":0,"message":"Nothing installed matches.)"));
  GPS_CHECK(!Contains(c.Tool("search_elements", R"({"query":"gpu"})"),
                      "\"message\""));
  GPS_CHECK(Contains(c.Tool("search_elements", "{}", true, [] { return true; }),
                     "cancelled"));

  std::puts("-- looking at one");
  GPS_CHECK(c.Tool("inspect_element", R"({"factory":"gpu"})")
                .rfind(R"({"factory":"gpu",)", 0) == 0);
  GPS_CHECK_EQ(c.No("inspect_element", R"({"factory":"none"})"),
               std::string("inspect_element: factory none was not found"));
}

// The studio's window, as far as a client sees of it: one document in front.
class Studio {
 public:
  Studio(engine::Engine& engine, const std::string& socket)
      : session(engine, {}),
        engine_(engine),
        host_(socket, [this](const ai::Ask& ask) { return Answer(ask); }) {
    GPS_CHECK(!host_.Listen());
    thread_ = std::thread([this] {
      while (!stop_) {
        pollfd ready{host_.fd(), POLLIN, 0};
        if (poll(&ready, 1, 10) > 0) host_.Serve();
      }
    });
  }
  Studio(const Studio&) = delete;
  Studio& operator=(const Studio&) = delete;
  ~Studio() {
    stop_ = true;
    thread_.join();
  }

  // Read and changed by the test between two questions only.
  doc::Session session;
  std::string id = "1";
  std::string who;
  int busy = 0;     // times it says so
  int touched = 0;  // times the user is faster
  int reread = 0;

 private:
  ai::Answered Answer(const ai::Ask& ask) {
    using What = ai::Ask::What;
    using Kind = ai::Refusal::Kind;
    who = ask.who;
    if (ask.what == What::kReread) ++reread;
    if (ask.what == What::kPut) {
      if (busy > 0) {
        --busy;
        return ai::Refusal{Kind::kBusy, "busy"};
      }
      if (touched > 0) {
        --touched;
        Add("tee");
      }
      if (ask.id != id || ask.at != session.at()) {
        return ai::Refusal{Kind::kChanged, "changed"};
      }
      session.Edit([&](model::Graph& g) -> std::optional<std::string> {
        g = std::get<model::Graph>(doc::ReadConf(ask.text));
        return std::nullopt;
      });
    }
    if (ask.what == What::kOpen) {
      session.New();
      session.Open(ask.path);
      id += "o";
    }
    if (ask.what == What::kSave) {
      if (auto why = session.Save(ask.path, ask.overwrite)) {
        return ai::Refusal{Kind::kNo, *why};
      }
    }
    return ai::Front{id, session.at(), session.path(),
                     doc::WriteConf(session.graph()), session.modified()};
  }

 public:
  void Add(const std::string& factory) {
    session.Edit([&](model::Graph& g) -> std::optional<std::string> {
      doc::Editor(g, engine_).Add(factory, {});
      return std::nullopt;
    });
  }

 private:
  engine::Engine& engine_;
  ai::Host host_;
  std::atomic<bool> stop_ = false;
  std::thread thread_;
};

void Live() {
  std::puts("-- no window: its own document");
  Client c;
  const std::string socket = c.folder.path() + "/window.sock";
  ai::Desk desk(c.session, socket);
  ai::Server server({c.session, c.engine, c.workshop, "", &desk}, c.log, "9.9");
  c.serves = &server;
  c.Ask("initialize", R"({"clientInfo":{"name":"claude-code"}})");
  const auto add = [&c](const std::string& factory) {
    return R"({"operations":[{"op":"add_element","factory":")" + factory +
           "\"}]}";
  };
  GPS_CHECK(Contains(c.Tool("get_pipeline_state"), "your own"));
  c.Tool("edit_pipeline", add("videotestsrc"));
  auto window = std::make_unique<Studio>(c.engine, socket);
  c.Tool("edit_pipeline", add("fakesink"));
  GPS_CHECK(window->session.graph().elements().empty() &&
            c.session.graph().elements().size() == 2);
  std::puts("-- saved: from then on the window's");
  const std::string own = c.folder.path() + "/own.conf";
  c.Tool("save_pipeline", R"({"path":")" + own + "\"}");
  window->Add("videoconvert");
  GPS_CHECK(
      Contains(c.No("edit_pipeline", add("fakesink")), "get_pipeline_state"));
  GPS_CHECK(Contains(c.No("validate_pipeline"), "get_pipeline_state"));
  std::puts("-- a check may be the first thing asked: it changes nothing");
  {
    Client first;
    ai::Desk its(first.session, socket);
    ai::Server other({first.session, first.engine, first.workshop, "", &its},
                     first.log, "9.9");
    first.serves = &other;
    first.engine.on_validate = [](const model::Plan&,
                                  const engine::CancelToken&) {
      return engine::Report{};
    };
    first.Tool("validate_pipeline");
    GPS_CHECK(first.session.graph().elements().size() == 1);
  }
  GPS_CHECK(window->session.graph().elements().size() == 1);
  GPS_CHECK(Contains(c.Tool("get_pipeline_state"), "studio's window"));
  window->busy = 2;
  const std::string made = c.Tool("edit_pipeline", add("fakesink"));
  GPS_CHECK(Contains(made, "fakesink_1") && window->who == "claude-code");
  GPS_CHECK(window->session.graph().elements().size() == 2 &&
            window->session.CanUndo());

  std::puts("-- the user was faster: done again on what is there");
  window->touched = 1;
  c.Tool("edit_pipeline", add("autovideosink"));
  GPS_CHECK(window->session.graph().elements().size() == 4);
  window->touched = 9;
  GPS_CHECK(Contains(c.No("edit_pipeline", add("fakesink")), "the user"));
  window->touched = 0;
  c.engine.on_validate = [](const model::Plan&, const engine::CancelToken&) {
    engine::Report r;
    r.status = engine::Report::Status::kOk;
    return r;
  };
  c.Tool("validate_pipeline");
  GPS_CHECK(!Contains(c.Tool("get_pipeline_state"), R"("validation":null)"));

  std::puts("-- saved and opened there");
  const std::string file = c.folder.path() + "/w.conf";
  c.Tool("save_pipeline", R"({"path":")" + file + "\"}");
  GPS_CHECK(window->session.path() == file && !window->session.modified());
  GPS_CHECK(Contains(c.Tool("get_pipeline_state"), R"("modified":false)"));
  GPS_CHECK(Contains(c.No("save_pipeline", R"({"path":")" + own + "\"}"),
                     "own.conf"));
  c.No("open_pipeline", R"({"path":"/nowhere/x.conf"})");
  GPS_CHECK(window->session.path() == file);
  c.Tool("open_pipeline", R"({"path":")" + own + "\"}");
  GPS_CHECK(window->session.path() == own);
  c.Tool("edit_pipeline", add("fakesink"));  // it was told of it
  GPS_CHECK(window->session.graph().elements().size() == 3);
  c.Tool("save_template", R"({"name":"three"})");
  GPS_CHECK(window->reread == 1);

  std::puts("-- another tab in front, then the window closed: told once");
  window->id = "2";
  const auto before = c.log.Last(1);
  GPS_CHECK(Contains(c.No("validate_pipeline"), "own.conf"));
  GPS_CHECK(c.log.Last(1) == before);  // it was not tried: no news for the user
  c.Tool("get_pipeline_state");
  window.reset();
  GPS_CHECK(Contains(c.No("edit_pipeline", add("fakesink")), "closed"));
  GPS_CHECK(Contains(c.Tool("get_pipeline_state"), R"("path":"")"));
  c.Tool("edit_pipeline", add("fakesink"));
  GPS_CHECK(c.session.graph().elements().size() == 1);
  const auto log =
      gps::os::ReadFile(c.folder.path() + "/audit/mcp_audit.jsonl");
  GPS_CHECK(log && Contains(*log, "\"window\"") && Contains(*log, "headless"));
}

// What the user reads later: only what was done, with its name.
void Told() {
  std::puts("-- what was done, in words");
  Client c;
  c.Tool("search_elements", R"({"query":"tee"})");  // only looks
  c.Edit(R"([{"op":"add_element","factory":"videotestsrc"}])");
  c.NoEdit(R"([{"op":"add_element","factory":"nothing"}])");
  const std::string file = c.folder.path() + "/door.conf";
  c.Tool("save_pipeline", R"({"path":")" + file + "\"}");
  c.No("open_pipeline", R"({"path":"/not/there/yard.conf"})");
  c.Tool("save_template", R"({"name":"three"})");
  c.No("build_custom_plugin", R"({"id":"grey"})");
  const auto done = c.log.Last(10);
  const std::vector<std::pair<std::string, bool>> expected{
      {"could not build the element grey: ", false},
      {"saved the template three", true},
      {"could not open yard.conf: ", false},
      {"saved door.conf", true},
      {"could not change it: ", false},
      {"added videotestsrc_0", true}};
  GPS_CHECK_EQ(done.size(), expected.size());
  for (size_t i = 0; i < done.size() && i < expected.size(); ++i) {
    const bool right = done[i].told.starts_with(expected[i].first) &&
                       done[i].ok == expected[i].second && !done[i].in_window;
    if (!right) std::printf("   told: %s\n", done[i].told.c_str());
    GPS_CHECK(right);
  }
  for (const auto& one : done) GPS_CHECK(!Contains(one.told, "{"));
}

}  // namespace

int main() {
  Protocol();
  Told();
  Arguments();
  Document();
  elements();
  SinkPads();
  Templates();
  Catalog();
  Live();
  return testing::Finish("tools_test");
}
