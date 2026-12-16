// tools_test.cc – a client's requests answered, with an engine that answers
// what it is told to.
// SPDX-License-Identifier: MIT
#include "ai/tools/tools.h"

#include <stdlib.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <memory>
#include <thread>
#include <utility>
#include <variant>

#include "ai/audit/audit.h"
#include "ai/tools/table.h"
#include "ai/transport/transport.h"
#include "doc/session/session.h"
#include "engine/api/api.h"
#include "engine/api/tests/fake.h"
#include "forge/workshop/workshop.h"
#include "json/json.h"
#include "model/catalog/catalog.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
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
using testing::contains;

namespace {

bool never() { return false; }

struct Run : engine::RunControl {  // plays until it is stopped
  explicit Run(std::shared_ptr<engine::RunObserver> o)
      : observer(std::move(o)) {}
  void stop() override { stopped = true; }
  bool WaitFor(std::int64_t ms) override {
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
    return stopped;
  }
  engine::RunResult wait() override {
    engine::MetricsSample s;
    s.elements.resize(1);
    s.elements[0].element = "v_0";
    s.elements[0].output_buffers = 8;
    s.elements[0].processing_ms = 2;
    observer->sample(s);
    s.elements[0].output_buffers = 1;  // after the last whole interval
    s.elements[0].processing_ms = -1;
    observer->sample(s);
    return {engine::RunResult::End::kInterrupted, "", "", 7};
  }
  std::shared_ptr<engine::RunObserver> observer;
  bool stopped = false;
};

struct Deaf : engine::RunObserver {
  void log(const std::string&) override {}
  void finished(const engine::RunResult&) override {}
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

  Client() {
    engine.knows("videotestsrc", "<src", {"pattern", "is-live"});
    engine.knows("videoconvert", "sink|<src");
    engine.knows("autovideosink", "sink");
    engine.knows("fakesink", "sink");
    engine.knows("tee", "sink|<src_%u?");
    engine.on_run = [](const model::Plan&, const engine::RunOptions& o,
                       std::shared_ptr<engine::RunObserver> observer) {
      GPS_CHECK(o.measure);
      return engine::RunHandle(std::make_unique<Run>(std::move(observer)));
    };
  }

  Reply ask(const std::string& method, const std::string& params = "{}",
            const ai::Stop& stop = never) {
    const auto parsed = json::parse(params);
    GPS_CHECK(parsed);
    return server.answer({method, parsed ? *parsed : json::Value{},
                          "{\"method\":\"" + method + "\"}"},
                         stop);
  }
  json::Value result(const std::string& method,
                     const std::string& params = "{}") {
    const Reply r = ask(method, params);
    GPS_CHECK_EQ(r.code, 0);
    const auto v = json::parse(r.result);
    GPS_CHECK(v);
    return v ? *v : json::Value{};
  }
  // A tool's text; failed: it must say that it could not.
  std::string tool(const std::string& name, const std::string& arguments = "{}",
                   bool failed = false, const ai::Stop& stop = never) {
    const Reply r = ask(
        "tools/call",
        "{\"name\":\"" + name + "\",\"arguments\":" + arguments + "}", stop);
    const auto v = json::parse(r.result);
    GPS_CHECK(r.code == 0 && v && v->find("content") &&
              v->find("content")->items.size() == 1);
    if (!v || !v->find("content")) return "";
    const std::string text = v->find("content")->items[0].find("text")->text;
    if (v->find("isError")->boolean != failed) {
      std::printf("   said: %s\n", text.c_str());
    }
    GPS_CHECK_EQ(v->find("isError")->boolean, failed);
    return text;
  }
  std::string no(const std::string& name, const std::string& arguments = "{}") {
    return tool(name, arguments, true);
  }
  std::string edit(const std::string& operations) {
    return tool("edit_pipeline", "{\"operations\":" + operations + "}");
  }
  std::string NoEdit(const std::string& operations) {
    return no("edit_pipeline", "{\"operations\":" + operations + "}");
  }
};

std::string recorded(const Client& c) {
  std::ifstream in(c.folder.path() + "/audit/mcp_audit.jsonl");
  return {std::istreambuf_iterator<char>(in), {}};
}

void protocol() {
  std::puts("-- the protocol");
  Client c;
  for (const auto& [asked, given] :
       {std::pair<std::string, std::string>{"2024-11-05", "2024-11-05"},
        {"2025-03-26", "2025-03-26"},
        {"1999", "2025-06-18"}}) {
    GPS_CHECK_EQ(
        c.result("initialize", "{\"protocolVersion\":\"" + asked + "\"}")
            .find("protocolVersion")
            ->text,
        given);
  }
  const auto hello = c.result(
      "initialize", "{\"clientInfo\":{\"name\":\"me\",\"version\":\"2\"}}");
  GPS_CHECK(hello.find("serverInfo")->find("name")->text == "gps-mcp" &&
            hello.find("serverInfo")->find("version")->text == "9.9");
  GPS_CHECK(hello.find("capabilities")->members.size() == 3);
  const std::string manual = c.tool("get_studio_manual"),
                    told = hello.find("instructions")->text;
  GPS_CHECK(contains(told, "## 3. The loop") &&
            contains(told, "get_studio_manual") && !contains(told, "## 4."));
  GPS_CHECK(manual.rfind(told.substr(0, told.find("\nThe rest")), 0) == 0);
  GPS_CHECK_EQ(c.ask("nothing").code, -32601);

  std::puts("-- the manual names everything");
  for (const auto& t : ai::tools()) {
    GPS_CHECK(contains(manual, "| `" + t.name + "` |"));
  }
  for (const auto& o : ai::operations()) {
    GPS_CHECK(contains(manual, "| `" + o.name + "` |"));
  }
  GPS_CHECK(contains(manual,
                     "| `remove_element` | `element`; optional `autoHeal` |") &&
            contains(manual, "validate (`validate_pipeline`)"));

  std::puts("-- its example works");
  const size_t from = manual.find("```json\n") + 8;
  const std::string edited = c.tool(
      "edit_pipeline", manual.substr(from, manual.find("```", from) - from));
  GPS_CHECK(
      contains(edited,
               "{\"ok\":true,\"created\":[\"videotestsrc_0\",\"videoconvert_"
               "1\",\"autovideosink_2\"],\"graph\":{"));

  std::puts("-- resources and prompts");
  const auto resources = c.result("resources/list"),
             prompts = c.result("prompts/list");
  for (const auto& r : resources.find("resources")->items) {
    const auto one =
        c.result("resources/read", "{\"uri\":\"" + r.find("uri")->text + "\"}")
            .find("contents")
            ->items[0];
    GPS_CHECK(one.find("mimeType")->text == r.find("mimeType")->text &&
              one.find("uri")->text == r.find("uri")->text &&
              !one.find("text")->text.empty());
  }
  GPS_CHECK_EQ(
      std::string(c.result("resources/read",
                           R"({"uri":"gps://workspace/active-pipeline"})")
                      .find("contents")
                      ->items[0]
                      .find("text")
                      ->text),
      c.tool("get_pipeline_state"));
  GPS_CHECK(c.ask("resources/read", R"({"uri":"gps://x"})").code == -32602 &&
            c.ask("resources/read").code == -32602);
  for (const auto& p : prompts.find("prompts")->items) {
    for (const auto& a : p.find("arguments")->items) {
      const auto one = c.result(
          "prompts/get", "{\"name\":\"" + p.find("name")->text +
                             "\",\"arguments\":{\"" + a.find("name")->text +
                             "\":\"count cars\"}}");
      GPS_CHECK(contains(
          one.find("messages")->items[0].find("content")->find("text")->text,
          "count cars"));
    }
  }
  GPS_CHECK(resources.find("resources")->items.size() == 5 &&
            prompts.find("prompts")->items.size() == 3);
  GPS_CHECK(c.ask("prompts/get", R"({"name":"x"})").code == -32602 &&
            c.ask("prompts/get", R"({"name":"architect_pipeline"})").code == 0);

  std::puts("-- the list of tools");
  const auto list = c.result("tools/list");
  for (const auto& t : list.find("tools")->items) {
    GPS_CHECK(t.find("inputSchema")->find("type")->text == "object" &&
              t.find("inputSchema")->find("properties")->type ==
                  json::Value::Type::kObject);
    const std::string& name = t.find("name")->text;
    const bool reads =
        name.rfind("get_", 0) == 0 || name.rfind("list_", 0) == 0 ||
        name.rfind("inspect_", 0) == 0 || name == "search_elements" ||
        name == "generate_host_integration_prompt";
    GPS_CHECK_EQ(t.find("annotations") != nullptr, reads);
    if (name != "edit_pipeline") continue;
    const auto& fields = t.find("inputSchema")
                             ->find("properties")
                             ->find("operations")
                             ->find("items")
                             ->find("properties")
                             ->members;
    GPS_CHECK_EQ(fields.size(), size_t{18});
    for (const auto& [field, schema] : fields) {
      GPS_CHECK(!schema.find("description")->text.empty());
      GPS_CHECK(field != "x" && field != "alias");
      if (field == "op") {
        GPS_CHECK_EQ(schema.find("enum")->items.size(),
                     ai::operations().size());
      }
      if (field == "value") {
        GPS_CHECK_EQ(schema.find("type")->items.size(), size_t{4});
      }
      if (field == "srcPad") {
        GPS_CHECK(contains(schema.find("description")->text, "connect: ") &&
                  contains(schema.find("description")->text,
                           "disconnect, set_link_caps, set_sink_pad_props: "));
      }
    }
  }

  std::puts("-- what is recorded, and under which name");
  const std::string log = recorded(c);
  GPS_CHECK(contains(
      log,
      "\"clientName\":\"me\",\"clientVersion\":\"2\",\"mode\":\"headless\","
      "\"method\":\"tools/call\",\"toolOrResource\":\"get_studio_manual\""));
  GPS_CHECK(contains(log, "\"toolOrResource\":\"gps://x\"") &&
            contains(log, "\"errorSummary\":\"Unknown resource: gps://x\"") &&
            contains(log, "prompts/get"));
  GPS_CHECK(!contains(log, "tools/list") && !contains(log, "\"nothing\""));
}

void arguments() {
  std::puts("-- wrong calls");
  Client c;
  GPS_CHECK_EQ(c.no("nope"), std::string("Unknown tool: nope"));
  GPS_CHECK_EQ(c.no("inspect_element"),
               std::string("inspect_element: factory is missing"));
  GPS_CHECK_EQ(c.no("inspect_element", R"({"factory":null})"),
               std::string("inspect_element: factory is missing"));
  GPS_CHECK_EQ(c.no("inspect_element", R"({"factory":["a"]})"),
               std::string("inspect_element: factory must be text"));
  GPS_CHECK_EQ(
      c.no("inspect_element", R"({"name":"a"})"),
      std::string("inspect_element: unknown field \"name\"; it takes factory"));
  GPS_CHECK_EQ(
      c.no("validate_pipeline", R"({"a":1})"),
      std::string("validate_pipeline: unknown field \"a\"; it takes none"));
  GPS_CHECK_EQ(c.no("validate_pipeline", "[]"),
               std::string("validate_pipeline: arguments must be an object"));
  GPS_CHECK_EQ(
      c.no("search_elements", R"({"role":"mixer"})"),
      std::string("search_elements: role must be one of source, filter, sink"));
  GPS_CHECK_EQ(c.no("search_elements", R"({"limit":"5"})"),
               std::string("search_elements: limit must be a number"));
  GPS_CHECK_EQ(c.no("save_pipeline", R"({"overwrite":1})"),
               std::string("save_pipeline: overwrite must be true or false"));
  GPS_CHECK_EQ(
      c.no("edit_pipeline", R"({"operations":{}})"),
      std::string("edit_pipeline: operations must be a list of operations"));
  GPS_CHECK_EQ(c.no("edit_pipeline", R"({"operations":[]})"),
               std::string("edit_pipeline: operations is empty"));
  GPS_CHECK(c.result("tools/call", R"({"name":"get_pipeline_state"})")
                .find("isError")
                ->boolean == false);  // no arguments at all

  std::puts("-- wrong operations: the document stays as it was");
  GPS_CHECK_EQ(c.NoEdit("[3]"),
               std::string("edit_pipeline: op[0] is no object"));
  GPS_CHECK(contains(c.NoEdit("[{}]"),
                     "op[0] has no op; there are clear, add_element, "));
  GPS_CHECK(contains(c.NoEdit(R"([{"op":"auto_align"},{"op":"move"}])"),
                     "op[1] unknown operation \"move\"; there are clear"));
  const std::string before = c.tool("get_pipeline_state");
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
    if (!contains(said, "edit_pipeline: op[1] " + why)) {
      std::printf("   said: %s\n", said.c_str());
    }
    GPS_CHECK(contains(said, "edit_pipeline: op[1] " + why));
  }
  GPS_CHECK_EQ(c.tool("get_pipeline_state"), before);
}

void document() {
  std::puts("-- a document is made");
  Client c;
  GPS_CHECK_EQ(
      c.tool("get_pipeline_state"),
      std::string(
          R"({"graph":{"name":"pipeline","elements":[],"links":[],"exposed":[],"templates":[]},"path":"","modified":false,"validation":null})"));
  GPS_CHECK_EQ(
      c.tool("validate_pipeline"),
      std::string(
          R"({"status":"empty","message":"Pipeline is empty","complete":false,"diagnostics":[],"pads":[]})"));
  GPS_CHECK_EQ(
      c.no("probe_pipeline_metrics"),
      std::string("probe_pipeline_metrics: Cannot probe empty pipeline"));
  std::string said = c.edit(
      R"([{"op":"add_element","factory":"videotestsrc","id":"src","x":1,"y":2,
        "props":{"pattern":18,"is-live":true}},{"op":"add_element","factory":"tee","alias":"t","id":null},{"op":"add_element","factory":"fakesink","id":"one"},
        {"op":"add_element","factory":"fakesink","id":"gone"},{"op":"connect","src":"src","sink":"t","srcPad":"src","sinkPad":"sink"},
        {"op":"connect","src":"t","sink":"one","caps":"video/x-raw"},{"op":"remove_element","element":"gone"}])");
  GPS_CHECK(contains(
      said, R"("created":["videotestsrc_0","tee_1","fakesink_2"],"graph")"));
  GPS_CHECK(contains(said, R"("props":{"is-live":"true","pattern":"18"})") &&
            contains(said, R"("requestSrc":{"src_%u":1})"));
  GPS_CHECK(contains(
      said,
      R"({"srcElement":"tee_1","srcPad":"src_%u#0","sinkElement":"fakesink_2","sinkPad":"sink","caps":"video/x-raw","sinkPadProps":{}})"));

  std::puts("-- the other operations");
  said = c.edit(
      R"([{"op":"set_property","element":"videotestsrc_0","property":"pattern","value":null},
        {"op":"set_property","element":"videotestsrc_0","properties":{"is-live":false}},{"op":"set_link_caps","src":"tee_1","caps":""},
        {"op":"expose_param","name":"p","element":"videotestsrc_0","property":"pattern"},{"op":"disconnect","src":"videotestsrc_0"}])");
  GPS_CHECK(contains(said, R"("props":{"is-live":"false"})") &&
            !contains(said, "video/x-raw") &&
            contains(said, R"("exposed":[{"name":"p")"));
  GPS_CHECK(!contains(said, R"("srcElement":"videotestsrc_0")"));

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
  said = c.edit(
      R"([{"op":"add_gst_launch","description":"videotestsrc ! fakesink"},{"op":"set_property","element":"videotestsrc_4","property":"pattern","value":"ball"}])");
  GPS_CHECK(
      contains(
          said,
          R"("created":["videotestsrc_4","fakesink_5"],"warnings":["careful"],"graph")") &&
      contains(said, "\"ball\""));
  GPS_CHECK(contains(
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
  said = c.tool("validate_pipeline");
  GPS_CHECK(contains(said, R"({"status":"error","message":"bad",)") &&
            contains(said, R"("left":["tee_1","fakesink_2"]})"));
  GPS_CHECK(
      contains(c.tool("get_pipeline_state"), "\"validation\":" + said + "}"));
  c.edit(R"([{"op":"remove_element","element":"tee_1","autoHeal":false}])");
  GPS_CHECK(contains(c.tool("get_pipeline_state"), "\"validation\":null}"));

  std::puts(
      "-- measuring: it ends when the time is up, or when nobody waits for it");
  auto took = [&](const std::string& arguments, const ai::Stop& stop) {
    const auto began = std::chrono::steady_clock::now();
    const std::string said =
        c.tool("probe_pipeline_metrics", arguments, false, stop);
    GPS_CHECK(
        said.rfind(
            R"({"status":"interrupted","message":"","ms":7,"elements":[{"element":"v_0","ageMs":null)",
            0) == 0 &&
        contains(said, "\"processingMs\":2") &&
        contains(said, "\"outputBuffers\":9"));
    return std::chrono::duration<double, std::chrono::milliseconds::period>(
               std::chrono::steady_clock::now() - began)
        .count();
  };
  double ms = took(R"({"durationMs":1})", never);
  GPS_CHECK(ms >= 200 && ms < 1000);
  ms = took(R"({"durationMs":99999})", [] { return true; });
  GPS_CHECK(ms < 200);

  std::puts("-- a media file: taken apart, then each stream is read");
  const std::string movie = c.folder.path() + "/a.mp4",
                    arguments = "{\"path\":\"" + movie + "\"}";
  GPS_CHECK(contains(c.no("inspect_media", arguments),
                     "inspect_media: cannot read " + movie));
  std::ofstream(movie) << "12345";
  GPS_CHECK_EQ(c.no("inspect_media", arguments),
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
    observer->sample(s);
    observer->sample(s);
    return engine::RunHandle(std::make_unique<Run>(std::make_shared<Deaf>()));
  };
  GPS_CHECK_EQ(
      c.tool("inspect_media", arguments, false, [] { return true; }),
      "{\"path\":\"" + movie +
          "\",\"bytes\":5,\"status\":\"interrupted\",\"message\":\"\",\"ms\":7,"
          "\"streams\":[{\"caps\":\"src_%u#0!\",\"buffers\":14},{\"caps\":"
          "\"src_%u#1!\",\"buffers\":0}]}");

  std::puts("-- saving and opening");
  const std::string file = c.folder.path() + "/a.conf";
  GPS_CHECK_EQ(c.no("save_pipeline"),
               std::string("save_pipeline: name the file"));
  GPS_CHECK(contains(c.no("open_pipeline", "{\"path\":\"" + file + "\"}"),
                     "not saved"));
  GPS_CHECK_EQ(c.tool("save_pipeline", "{\"path\":\"" + file + "\"}"),
               "{\"path\":\"" + file + "\"}");
  GPS_CHECK_EQ(c.tool("save_pipeline"), "{\"path\":\"" + file + "\"}");
  std::ofstream(file + "2") << "x";
  GPS_CHECK(contains(c.no("save_pipeline", "{\"path\":\"" + file + "2\"}"),
                     "already"));
  c.tool("save_pipeline", "{\"path\":\"" + file + "2\",\"overwrite\":true}");
  const std::string opened =
      c.tool("open_pipeline", "{\"path\":\"" + file + "\"}");
  GPS_CHECK(
      opened.rfind("{\"path\":\"" + file + "\",\"modified\":false,\"graph\":{",
                   0) == 0 &&
      contains(opened, "fakesink_5"));

  std::puts("-- clear, then the names begin again");
  GPS_CHECK(contains(
      c.edit(
          R"([{"op":"add_element","factory":"tee","id":"t"},{"op":"clear"},{"op":"add_element","factory":"tee"}])"),
      R"("created":["tee_0"])"));
  GPS_CHECK(contains(
      c.NoEdit(
          R"([{"op":"add_element","factory":"tee","id":"t"},{"op":"clear"},{"op":"connect","src":"t","sink":"t"}])"),
      "no element named t"));

  std::puts("-- nobody waits: the next operation is not begun");
  int asked = 0;
  GPS_CHECK(contains(c.tool("edit_pipeline",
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
      c.tool("get_studio_manual", R"({"topic":"element-sdk"})");
  const size_t from = guide.find("```json\n") + 8;
  const std::string spec = guide.substr(
      from, guide.find("```", from) - from);  // the guide's own example
  GPS_CHECK(
      contains(c.no("get_studio_manual", R"({"topic":"x"})"),
               "topic must be one of driver-manual, element-sdk, runtime-sdk"));
  GPS_CHECK(contains(c.tool("get_studio_manual", R"({"topic":"runtime-sdk"})"),
                     "Pipeline::open("));
  GPS_CHECK_EQ(c.tool("list_custom_plugins"), std::string(R"({"plugins":[]})"));
  const std::string made = c.tool("scaffold_custom_plugin",
                                  "{\"spec\":" + spec + "}"),
                    folder = c.folder.path() + "/plugins/tint";
  GPS_CHECK(
      contains(made, R"("status":"ok","message":"","id":"tint","folder":")" +
                         folder + R"(","source":")" + folder + "/tint.cpp\""));
  GPS_CHECK(contains(
      c.tool("list_custom_plugins"),
      R"({"id":"tint","longName":"Tint","state":"needs-build","installed":"no")"));
  const auto code =
      json::parse(c.tool("get_custom_plugin_code", R"({"id":"tint"})"));
  const std::string source = code->find("code")->text;
  GPS_CHECK(
      code->find("path")->text == folder + "/tint.cpp" &&
      contains(source, "GstFlowReturn filterInPlace(VideoFrame& frame)") &&
      contains(source, "prop_amount_"));
  GPS_CHECK(contains(guide, "prop_amount_") &&
            contains(guide, "GstFlowReturn filterInPlace(VideoFrame& frame)"));

  const std::string changed = "{\"id\":\"tint\",\"source\":\"" +
                              json::escape(source + "// mine\n") + "\"}";
  GPS_CHECK(
      contains(c.tool("update_custom_plugin_code", changed), R"("id":"tint")"));
  std::string more = spec;
  more.replace(more.find("\"amount\""), 8, "\"strength\"");
  c.tool("scaffold_custom_plugin",
         "{\"spec\":\"" + json::escape(more) +
             "\"}");  // again, and as a text: the definition changes, the code
                      // stays
  const std::string now = c.tool("get_custom_plugin_code", R"({"id":"tint"})");
  GPS_CHECK(contains(now, "// mine") && contains(now, "prop_strength_") &&
            !contains(now, "prop_amount_"));

  GPS_CHECK_EQ(
      c.no(
          "scaffold_custom_plugin",
          R"({"spec":{"id":"x","longName":"X","ports":[{"name":"sink"}],"properties":[{"name":"a","defaultValue":"1"}]}})"),
      std::string("scaffold_custom_plugin: unknown key in the element "
                  "definition: defaultValue"));
  GPS_CHECK_EQ(
      c.no("scaffold_custom_plugin",
           R"({"spec":{"id":"tee","longName":"X","ports":[{"name":"sink"}]}})"),
      std::string(
          "scaffold_custom_plugin: The factory ID tee is already in use."));
  GPS_CHECK_EQ(
      c.no("scaffold_custom_plugin", R"({"spec":"{"})"),
      std::string(
          "scaffold_custom_plugin: The element definition is not valid JSON."));
  GPS_CHECK_EQ(c.no("scaffold_custom_plugin", R"({"spec":[]})"),
               std::string("scaffold_custom_plugin: spec must be an object"));
  for (const char* tool :
       {"get_custom_plugin_code", "update_custom_plugin_code",
        "build_custom_plugin"}) {
    GPS_CHECK(
        contains(c.no(tool, std::string(R"({"id":"none")") +
                                (tool[0] == 'u' ? R"(,"source":""})" : "}")),
                 "There is no plugin none."));
  }
  GPS_CHECK(contains(c.no("build_custom_plugin", R"({"id":"tint"})"),
                     "GpsElementSdkConfig.cmake was not found"));

  std::puts("-- a package: what is asked before it is made");
  GPS_CHECK_EQ(
      c.no("export_pipeline_so", R"({"moduleName":"m","outputDir":"out"})"),
      std::string("export_pipeline_so: outputDir out is not a full path; it "
                  "must start with /"));
  GPS_CHECK_EQ(
      c.no("export_pipeline_so", R"({"moduleName":"m","outputDir":"/out"})"),
      std::string("export_pipeline_so: Cannot export an empty pipeline."));
  c.edit(
      R"([{"op":"add_element","factory":"videotestsrc","id":"a"},{"op":"add_element","factory":"fakesink","id":"b"},{"op":"connect","src":"a","sink":"b"}])");
  GPS_CHECK(contains(
      c.no("export_pipeline_so", R"({"moduleName":"M","outputDir":"/out"})"),
      "must start with a lowercase letter"));
  GPS_CHECK(contains(
      c.no("export_pipeline_so", R"({"moduleName":"m","outputDir":"/out"})"),
      "The package kit was not found."));
  const std::string text = c.tool(
      "generate_host_integration_prompt",
      R"({"moduleName":"m","targetAudience":"Ayşe","extraNotes":"Soon."})");
  GPS_CHECK(contains(text, "**For:** Ayşe\n\n# m — Compiled") &&
            contains(text, "Pipeline::open(\"./libm.so\"") &&
            contains(text, "## Notes\n\nSoon.\n"));
  GPS_CHECK(contains(
      c.no("generate_host_integration_prompt", R"({"moduleName":"gstm"})"),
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
  c.edit(
      R"([{"op":"add_element","factory":"videotestsrc","id":"a"},{"op":"add_element","factory":"fakesink","id":"b"}])");
  GPS_CHECK(contains(
      c.edit(
          R"([{"op":"connect","src":"videotestsrc_0","sink":"fakesink_1","sinkPadProps":{"xpos":640,"alpha":null}}])"),
      R"("sinkPadProps":{"xpos":"640"})"));
  GPS_CHECK(contains(
      c.edit(
          R"([{"op":"set_sink_pad_props","src":"videotestsrc_0","sinkPadProps":{"xpos":null,"ypos":"5"}}])"),
      R"("sinkPadProps":{"ypos":"5"})"));
  GPS_CHECK(contains(
      c.NoEdit(
          R"([{"op":"set_property","element":"fakesink_1","property":"sink_1::xpos","value":3}])"),
      R"(give it as sinkPadProps {"xpos": ..} to connect)"));
  GPS_CHECK(contains(
      c.NoEdit(
          R"([{"op":"add_element","factory":"fakesink","props":{"sink_1::xpos":3}}])"),
      "op[0] add_element: sink_1::xpos is a property of a pad"));
}

void templates() {
  std::puts("-- templates: saved, listed, looked at, used");
  Client c;
  GPS_CHECK_EQ(c.tool("list_templates"), std::string(R"({"templates":[]})"));
  GPS_CHECK_EQ(c.no("save_template", R"({"name":"cam"})"),
               std::string("save_template: there is nothing in the document"));
  c.edit(
      R"([{"op":"add_element","factory":"videotestsrc","id":"a"},{"op":"add_element","factory":"videoconvert","id":"b"},
               {"op":"connect","src":"a","sink":"b"},{"op":"expose_param","name":"pattern","element":"a","property":"pattern"}])");
  GPS_CHECK_EQ(c.tool("save_template", R"({"name":"cam"})"),
               std::string(R"({"ok":true,"name":"cam"})"));
  GPS_CHECK(contains(c.no("save_template", R"({"name":"cam"})"),
                     "there is a template at"));
  c.tool("save_template", R"({"name":"cam","overwrite":true})");
  GPS_CHECK(contains(
      c.tool("list_templates"),
      R"({"name":"cam","path":")" + c.folder.path() +
          R"(/templates/cam.conf","elements":["videotestsrc","videoconvert"],"parameters":["pattern"]})"));
  const std::string seen = c.tool("inspect_template", R"({"template":"cam"})");
  GPS_CHECK(
      contains(seen,
               R"("pads":[{"name":"videoconvert_1.src","direction":"src",)") &&
      contains(seen, R"({"name":"pattern","sets":"videotestsrc_0.pattern"})"));
  GPS_CHECK(contains(c.no("inspect_template", R"({"template":"x"})"),
                     "template x: not found in"));

  const std::string made = c.edit(
      R"([{"op":"clear"},{"op":"add_template","template":"cam","id":"one","props":{"pattern":"ball"}},
        {"op":"add_template","template":"cam","id":"two"},{"op":"remove_element","element":"two"},{"op":"add_element","factory":"fakesink","id":"k"},
        {"op":"connect","src":"one","sink":"k"}])");
  GPS_CHECK(
      contains(made, R"("created":["cam_0","fakesink_2"])") &&
      contains(
          made,
          R"({"id":"cam_0","template":"cam","parameters":{"pattern":"ball"}})"));
  GPS_CHECK(contains(
      made,
      R"("srcElement":"cam_0","srcPad":"videoconvert_1.src","sinkElement":"fakesink_2")"));
  GPS_CHECK(contains(
      c.NoEdit(R"([{"op":"add_template","template":"cam","props":{"x":1}}])"),
      "op[0] add_template: template cam has no parameter x; it has pattern"));
  GPS_CHECK(contains(
      c.edit(
          R"([{"op":"set_property","element":"cam_0","property":"pattern","value":"snow"}])"),
      R"("pattern":"snow")"));
  std::ofstream(c.folder.path() + "/templates/bad.conf") << "x";
  GPS_CHECK(contains(c.tool("list_templates"), R"({"name":"bad",)") &&
            contains(c.tool("list_templates"), R"("error":")"));
}

void catalog() {
  std::puts("-- searching");
  Client c;
  c.engine.known.clear();
  auto knows = [&](const std::string& name, const std::string& klass,
                   const std::string& caps = "") {
    c.engine.knows(name, "sink|<src");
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
    const auto v = json::parse(c.tool("search_elements", arguments));
    std::string names;
    for (const auto& e : v->find("elements")->items) {
      names += e.find("factory")->text + " ";
    }
    return names + v->find("total")->text;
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
  GPS_CHECK(contains(c.tool("search_elements", "{}", true, [] { return true; }),
                     "cancelled"));

  std::puts("-- looking at one");
  GPS_CHECK(c.tool("inspect_element", R"({"factory":"gpu"})")
                .rfind(R"({"factory":"gpu",)", 0) == 0);
  GPS_CHECK_EQ(c.no("inspect_element", R"({"factory":"none"})"),
               std::string("inspect_element: factory none was not found"));
}

}  // namespace

int main() {
  protocol();
  arguments();
  document();
  elements();
  SinkPads();
  templates();
  catalog();
  return testing::finish("tools_test");
}
