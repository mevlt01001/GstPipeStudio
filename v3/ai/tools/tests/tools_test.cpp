// tools_test.cpp – a client's requests answered, with an engine that answers what it is told to.
#include "ai/tools/tools.h"

#include <stdlib.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <thread>

#include "ai/tools/table.h"
#include "engine/api/tests/fake.h"
#include "testing/check.h"

using namespace gps;
using ai::Reply;
using ai::Request;
using testing::contains;

namespace {

bool never() { return false; }

struct Run : engine::RunControl {  // plays until it is stopped
    explicit Run(std::shared_ptr<engine::RunObserver> o) : observer(std::move(o)) {}
    void stop() override { stopped = true; }
    bool waitFor(long ms) override {
        std::this_thread::sleep_for(std::chrono::milliseconds(ms));
        return stopped;
    }
    engine::RunResult wait() override {
        engine::MetricsSample s;
        s.elements.resize(1);
        s.elements[0].element = "v_0";
        s.elements[0].outputBuffers = 8;
        s.elements[0].processingMs = 2;
        observer->sample(s);
        s.elements[0].outputBuffers = 1;  // after the last whole interval
        s.elements[0].processingMs = -1;
        observer->sample(s);
        return {engine::RunResult::End::Interrupted, "", "", 7};
    }
    std::shared_ptr<engine::RunObserver> observer;
    bool stopped = false;
};

struct Deaf : engine::RunObserver {
    void log(const std::string&) override {}
    void finished(const engine::RunResult&) override {}
};

class Folder {  // a temporary one
public:
    Folder() { CHECK(mkdtemp(path_)); }
    ~Folder() { std::filesystem::remove_all(path_); }
    std::string path() const { return path_; }

private:
    char path_[40] = "/tmp/gps-tools-XXXXXX";
};

struct Client {
    Folder folder;
    testing::FakeEngine engine;
    doc::Session session{engine, {}};
    ai::AuditLog log{folder.path() + "/audit"};
    ai::Server server{{session, engine}, log, "9.9"};

    Client() {
        engine.knows("videotestsrc", "<src", {"pattern", "is-live"});
        engine.knows("videoconvert", "sink|<src");
        engine.knows("autovideosink", "sink");
        engine.knows("fakesink", "sink");
        engine.knows("tee", "sink|<src_%u?");
        engine.onRun = [](const model::Plan&, const engine::RunOptions& o, std::shared_ptr<engine::RunObserver> observer) {
            CHECK(o.measure);
            return engine::RunHandle(std::make_unique<Run>(std::move(observer)));
        };
    }

    Reply ask(const std::string& method, const std::string& params = "{}", const ai::Stop& stop = never) {
        const auto parsed = json::parse(params);
        CHECK(parsed);
        return server.answer({method, parsed ? *parsed : json::Value{}, "{\"method\":\"" + method + "\"}"}, stop);
    }
    json::Value result(const std::string& method, const std::string& params = "{}") {
        const Reply r = ask(method, params);
        CHECK_EQ(r.code, 0);
        const auto v = json::parse(r.result);
        CHECK(v);
        return v ? *v : json::Value{};
    }
    // A tool's text; failed: it must say that it could not.
    std::string tool(const std::string& name, const std::string& arguments = "{}", bool failed = false, const ai::Stop& stop = never) {
        const Reply r = ask("tools/call", "{\"name\":\"" + name + "\",\"arguments\":" + arguments + "}", stop);
        const auto v = json::parse(r.result);
        CHECK(r.code == 0 && v && v->find("content") && v->find("content")->items.size() == 1);
        if (!v || !v->find("content")) return "";
        const std::string text = v->find("content")->items[0].find("text")->text;
        if (v->find("isError")->boolean != failed) std::printf("   said: %s\n", text.c_str());
        CHECK_EQ(v->find("isError")->boolean, failed);
        return text;
    }
    std::string no(const std::string& name, const std::string& arguments = "{}") { return tool(name, arguments, true); }
    std::string edit(const std::string& operations) { return tool("edit_pipeline", "{\"operations\":" + operations + "}"); }
    std::string noEdit(const std::string& operations) { return no("edit_pipeline", "{\"operations\":" + operations + "}"); }
};

std::string recorded(const Client& c) {
    std::ifstream in(c.folder.path() + "/audit/mcp_audit.jsonl");
    return {std::istreambuf_iterator<char>(in), {}};
}

void protocol() {
    std::puts("-- the protocol");
    Client c;
    for (const auto& [asked, given] : {std::pair<std::string, std::string>{"2024-11-05", "2024-11-05"}, {"2025-03-26", "2025-03-26"}, {"1999", "2025-06-18"}})
        CHECK_EQ(c.result("initialize", "{\"protocolVersion\":\"" + asked + "\"}").find("protocolVersion")->text, given);
    const auto hello = c.result("initialize", "{\"clientInfo\":{\"name\":\"me\",\"version\":\"2\"}}");
    CHECK(hello.find("serverInfo")->find("name")->text == "gps-mcp" && hello.find("serverInfo")->find("version")->text == "9.9");
    CHECK(hello.find("capabilities")->members.size() == 3);
    const std::string manual = c.tool("get_studio_manual"), told = hello.find("instructions")->text;
    CHECK(contains(told, "## 3. The loop") && contains(told, "get_studio_manual") && !contains(told, "## 4."));
    CHECK(manual.rfind(told.substr(0, told.find("\nThe rest")), 0) == 0);
    CHECK_EQ(c.ask("nothing").code, -32601);

    std::puts("-- the manual names everything");
    for (const auto& t : ai::tools()) CHECK(contains(manual, "| `" + t.name + "` |"));
    for (const auto& o : ai::operations()) CHECK(contains(manual, "| `" + o.name + "` |"));
    CHECK(contains(manual, "| `remove_element` | `element`; optional `autoHeal` |") && contains(manual, "validate (`validate_pipeline`)"));

    std::puts("-- its example works");
    const size_t from = manual.find("```json\n") + 8;
    const std::string edited = c.tool("edit_pipeline", manual.substr(from, manual.find("```", from) - from));
    CHECK(contains(edited, "{\"ok\":true,\"created\":[\"videotestsrc_0\",\"videoconvert_1\",\"autovideosink_2\"],\"graph\":{"));

    std::puts("-- resources and prompts");
    const auto resources = c.result("resources/list"), prompts = c.result("prompts/list");
    for (const auto& r : resources.find("resources")->items) {
        const auto one = c.result("resources/read", "{\"uri\":\"" + r.find("uri")->text + "\"}").find("contents")->items[0];
        CHECK(one.find("mimeType")->text == r.find("mimeType")->text && one.find("uri")->text == r.find("uri")->text && !one.find("text")->text.empty());
    }
    CHECK_EQ(std::string(c.result("resources/read", R"({"uri":"gps://workspace/active-pipeline"})").find("contents")->items[0].find("text")->text), c.tool("get_pipeline_state"));
    CHECK(c.ask("resources/read", R"({"uri":"gps://x"})").code == -32602 && c.ask("resources/read").code == -32602);
    for (const auto& p : prompts.find("prompts")->items) {
        const auto one = c.result("prompts/get", "{\"name\":\"" + p.find("name")->text + "\",\"arguments\":{\"goal\":\"count cars\"}}");
        CHECK(contains(one.find("messages")->items[0].find("content")->find("text")->text, "count cars"));
    }
    CHECK(c.ask("prompts/get", R"({"name":"x"})").code == -32602 && c.ask("prompts/get", R"({"name":"architect_pipeline"})").code == 0);

    std::puts("-- the list of tools");
    const auto list = c.result("tools/list");
    for (const auto& t : list.find("tools")->items) {
        CHECK(t.find("inputSchema")->find("type")->text == "object" && t.find("inputSchema")->find("properties")->type == json::Value::Type::Object);
        const std::string& name = t.find("name")->text;
        const bool reads = name == "get_studio_manual" || name == "get_pipeline_state" || name == "search_elements" || name == "inspect_element" ||
                           name == "inspect_media";
        CHECK_EQ(t.find("annotations") != nullptr, reads);
        if (name != "edit_pipeline") continue;
        const auto& fields = t.find("inputSchema")->find("properties")->find("operations")->find("items")->find("properties")->members;
        CHECK_EQ(fields.size(), size_t{16});
        for (const auto& [field, schema] : fields) {
            CHECK(!schema.find("description")->text.empty());
            CHECK(field != "x" && field != "alias");
            if (field == "op") CHECK_EQ(schema.find("enum")->items.size(), ai::operations().size());
            if (field == "value") CHECK_EQ(schema.find("type")->items.size(), size_t{4});
            if (field == "srcPad") CHECK(contains(schema.find("description")->text, "connect: ") && contains(schema.find("description")->text, "disconnect, set_link_caps: "));
        }
    }

    std::puts("-- what is recorded, and under which name");
    const std::string log = recorded(c);
    CHECK(contains(log, "\"clientName\":\"me\",\"clientVersion\":\"2\",\"mode\":\"headless\",\"method\":\"tools/call\",\"toolOrResource\":\"get_studio_manual\""));
    CHECK(contains(log, "\"toolOrResource\":\"gps://x\"") && contains(log, "\"errorSummary\":\"Unknown resource: gps://x\"") && contains(log, "prompts/get"));
    CHECK(!contains(log, "tools/list") && !contains(log, "\"nothing\""));
}

void arguments() {
    std::puts("-- wrong calls");
    Client c;
    CHECK_EQ(c.no("nope"), std::string("Unknown tool: nope"));
    CHECK_EQ(c.no("inspect_element"), std::string("inspect_element: factory is missing"));
    CHECK_EQ(c.no("inspect_element", R"({"factory":null})"), std::string("inspect_element: factory is missing"));
    CHECK_EQ(c.no("inspect_element", R"({"factory":["a"]})"), std::string("inspect_element: factory must be text"));
    CHECK_EQ(c.no("inspect_element", R"({"name":"a"})"), std::string("inspect_element: unknown field \"name\"; it takes factory"));
    CHECK_EQ(c.no("validate_pipeline", R"({"a":1})"), std::string("validate_pipeline: unknown field \"a\"; it takes none"));
    CHECK_EQ(c.no("validate_pipeline", "[]"), std::string("validate_pipeline: arguments must be an object"));
    CHECK_EQ(c.no("search_elements", R"({"role":"mixer"})"), std::string("search_elements: role must be one of source, filter, sink"));
    CHECK_EQ(c.no("search_elements", R"({"limit":"5"})"), std::string("search_elements: limit must be a number"));
    CHECK_EQ(c.no("save_pipeline", R"({"overwrite":1})"), std::string("save_pipeline: overwrite must be true or false"));
    CHECK_EQ(c.no("edit_pipeline", R"({"operations":{}})"), std::string("edit_pipeline: operations must be a list of operations"));
    CHECK_EQ(c.no("edit_pipeline", R"({"operations":[]})"), std::string("edit_pipeline: operations is empty"));
    CHECK(c.result("tools/call", R"({"name":"get_pipeline_state"})").find("isError")->boolean == false);  // no arguments at all

    std::puts("-- wrong operations: the document stays as it was");
    CHECK_EQ(c.noEdit("[3]"), std::string("edit_pipeline: op[0] is no object"));
    CHECK(contains(c.noEdit("[{}]"), "op[0] has no op; there are clear, add_element, "));
    CHECK(contains(c.noEdit(R"([{"op":"auto_align"},{"op":"move"}])"), "op[1] unknown operation \"move\"; there are clear"));
    const std::string before = c.tool("get_pipeline_state");
    for (const auto& [op, why] : {std::pair<std::string, std::string>
             {R"({"op":"connect","source":"a","sink":"b"})", "connect: unknown field \"source\"; it takes src, sink, srcPad, sinkPad, caps"},
             {R"({"op":"connect","src":"a"})", "connect: sink is missing"},
             {R"({"op":"connect","src":"a","sink":"nothing"})", "connect: there is no element named nothing"},
             {R"({"op":"add_element"})", "add_element: factory is missing"},
             {R"({"op":"add_element","factory":"nosuch"})", "add_element: factory nosuch was not found"},
             {R"({"op":"add_element","factory":"tee","props":{"a":[]}})", "add_element: props must be an object with a text"},
             {R"({"op":"add_element","factory":"videotestsrc","props":{"pattern":null}})", "add_element: props must be an object with a text"},
             {R"({"op":"set_property","element":"a","property":"pattern"})", "set_property: value is missing; null is the property's default"},
             {R"({"op":"set_property","element":"a","value":1})", "set_property: give either"},
             {R"({"op":"set_property","element":"a","property":"pattern","value":1,"properties":{}})", "set_property: give either"},
             {R"({"op":"set_property","element":"a","property":"speed","value":1})", "set_property: videotestsrc_0 (videotestsrc) has no property speed"},
             {R"({"op":"remove_element","element":"a","autoHeal":"yes"})", "remove_element: autoHeal must be true or false"},
             {R"({"op":"expose_param","name":"p","element":"b","property":"pattern"})", "expose_param: there is no element named b"},
             {R"({"op":"set_link_caps","src":"a","caps":"video/x-raw"})", "set_link_caps: videotestsrc_0 has no linked src pad"},
             {R"({"op":"disconnect","src":"a"})", "disconnect: videotestsrc_0 has no linked src pad"},
             {R"({"op":"add_gst_launch","description":"x"})", "add_gst_launch: fake"}}) {
        const std::string said = c.noEdit(R"([{"op":"add_element","factory":"videotestsrc","id":"a"},)" + op + "]");
        if (!contains(said, "edit_pipeline: op[1] " + why)) std::printf("   said: %s\n", said.c_str());
        CHECK(contains(said, "edit_pipeline: op[1] " + why));
    }
    CHECK_EQ(c.tool("get_pipeline_state"), before);
}

void document() {
    std::puts("-- a document is made");
    Client c;
    CHECK_EQ(c.tool("get_pipeline_state"),
             std::string(R"({"graph":{"name":"pipeline","elements":[],"links":[],"exposed":[],"templates":[]},"path":"","modified":false,"validation":null})"));
    CHECK_EQ(c.tool("validate_pipeline"), std::string(R"({"status":"empty","message":"Pipeline is empty","complete":false,"diagnostics":[],"pads":[]})"));
    CHECK_EQ(c.no("probe_pipeline_metrics"), std::string("probe_pipeline_metrics: Cannot probe empty pipeline"));
    std::string said = c.edit(R"([{"op":"add_element","factory":"videotestsrc","id":"src","x":1,"y":2,
        "props":{"pattern":18,"is-live":true}},{"op":"add_element","factory":"tee","alias":"t","id":null},{"op":"add_element","factory":"fakesink","id":"one"},
        {"op":"add_element","factory":"fakesink","id":"gone"},{"op":"connect","src":"src","sink":"t","srcPad":"src","sinkPad":"sink"},
        {"op":"connect","src":"t","sink":"one","caps":"video/x-raw"},{"op":"remove_element","element":"gone"}])");
    CHECK(contains(said, R"("created":["videotestsrc_0","tee_1","fakesink_2"],"graph")"));
    CHECK(contains(said, R"("props":{"is-live":"true","pattern":"18"})") && contains(said, R"("requestSrc":{"src_%u":1})"));
    CHECK(contains(said, R"({"srcElement":"tee_1","srcPad":"src_%u#0","sinkElement":"fakesink_2","sinkPad":"sink","caps":"video/x-raw","sinkPadProps":{}})"));

    std::puts("-- the other operations");
    said = c.edit(R"([{"op":"set_property","element":"videotestsrc_0","property":"pattern","value":null},
        {"op":"set_property","element":"videotestsrc_0","properties":{"is-live":false}},{"op":"set_link_caps","src":"tee_1","caps":""},
        {"op":"expose_param","name":"p","element":"videotestsrc_0","property":"pattern"},{"op":"disconnect","src":"videotestsrc_0"}])");
    CHECK(contains(said, R"("props":{"is-live":"false"})") && !contains(said, "video/x-raw") && contains(said, R"("exposed":[{"name":"p")"));
    CHECK(!contains(said, R"("srcElement":"videotestsrc_0")"));

    std::puts("-- add_gst_launch: in its turn, so what follows can use it");
    c.engine.onImport = [](const std::string& text) -> std::variant<model::Imported, std::string> {
        CHECK_EQ(text, std::string("videotestsrc ! fakesink"));
        model::Imported i;
        i.plan.elements = {{"a", "videotestsrc", {}, {}}, {"b", "fakesink", {}, {}}};
        i.plan.links = {{{"a", "src", -1}, {"b", "sink"}, "", {}}};
        i.warnings = {"careful"};
        return i;
    };
    said = c.edit(R"([{"op":"add_gst_launch","description":"videotestsrc ! fakesink"},{"op":"set_property","element":"videotestsrc_4","property":"pattern","value":"ball"}])");
    CHECK(contains(said, R"("created":["videotestsrc_4","fakesink_5"],"warnings":["careful"],"graph")") && contains(said, "\"ball\""));
    CHECK(contains(c.noEdit(R"([{"op":"add_gst_launch","description":"videotestsrc ! fakesink"},{"op":"disconnect","src":"none"}])"), "op[1] disconnect"));
    CHECK_EQ(c.session.graph().elements().size(), size_t{5});

    std::puts("-- validation, forgotten after a change");
    c.engine.onValidate = [](const model::Plan&, const engine::CancelToken&) {
        engine::Report r;
        r.status = engine::Report::Status::Error;
        r.message = "bad";
        return r;
    };
    said = c.tool("validate_pipeline");
    CHECK(contains(said, R"({"status":"error","message":"bad",)") && contains(said, R"("left":["tee_1","fakesink_2"]})"));
    CHECK(contains(c.tool("get_pipeline_state"), "\"validation\":" + said + "}"));
    c.edit(R"([{"op":"remove_element","element":"tee_1","autoHeal":false}])");
    CHECK(contains(c.tool("get_pipeline_state"), "\"validation\":null}"));

    std::puts("-- measuring: it ends when the time is up, or when nobody waits for it");
    auto took = [&](const std::string& arguments, const ai::Stop& stop) {
        const auto began = std::chrono::steady_clock::now();
        const std::string said = c.tool("probe_pipeline_metrics", arguments, false, stop);
        CHECK(said.rfind(R"({"status":"interrupted","message":"","ms":7,"elements":[{"element":"v_0","ageMs":null)", 0) == 0 && contains(said, "\"processingMs\":2") &&
              contains(said, "\"outputBuffers\":9"));
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
    };
    double ms = took(R"({"durationMs":1})", never);
    CHECK(ms >= 200 && ms < 1000);
    ms = took(R"({"durationMs":99999})", [] { return true; });
    CHECK(ms < 200);

    std::puts("-- a media file: taken apart, then each stream is read");
    const std::string movie = c.folder.path() + "/a.mp4", arguments = "{\"path\":\"" + movie + "\"}";
    CHECK(contains(c.no("inspect_media", arguments), "inspect_media: cannot read " + movie));
    std::ofstream(movie) << "12345";
    CHECK_EQ(c.no("inspect_media", arguments), "inspect_media: " + movie + ": bad");
    c.engine.onValidate = [&](const model::Plan& plan, const engine::CancelToken&) {
        CHECK(plan.elements.size() == 2 && plan.elements[0].props.at("location") == movie);
        engine::Report r;
        for (const char* pad : {"sink", "src_%u#0", "src_%u#1"}) {
            engine::PadReport p;
            p.element = "streams";
            p.identity = pad;
            p.isSrc = p.identity != "sink";
            p.caps = p.identity + "!";
            r.pads.push_back(p);
        }
        return r;
    };
    c.engine.onRun = [](const model::Plan& plan, const engine::RunOptions&, std::shared_ptr<engine::RunObserver> observer) {
        CHECK(plan.elements.size() == 4 && plan.links.size() == 3 && model::displayName(plan.links[2].src) == "streams.src_%u#1" && plan.links[2].sink.element == "end1");
        engine::MetricsSample s;
        s.elements.resize(4);
        s.elements[2].inputBuffers = 7;
        observer->sample(s);
        observer->sample(s);
        return engine::RunHandle(std::make_unique<Run>(std::make_shared<Deaf>()));
    };
    CHECK_EQ(c.tool("inspect_media", arguments, false, [] { return true; }), "{\"path\":\"" + movie + "\",\"bytes\":5,\"status\":\"interrupted\",\"message\":\"\",\"ms\":7,"
             "\"streams\":[{\"caps\":\"src_%u#0!\",\"buffers\":14},{\"caps\":\"src_%u#1!\",\"buffers\":0}]}");

    std::puts("-- saving and opening");
    const std::string file = c.folder.path() + "/a.conf";
    CHECK_EQ(c.no("save_pipeline"), std::string("save_pipeline: name the file"));
    CHECK(contains(c.no("open_pipeline", "{\"path\":\"" + file + "\"}"), "not saved"));
    CHECK_EQ(c.tool("save_pipeline", "{\"path\":\"" + file + "\"}"), "{\"path\":\"" + file + "\"}");
    CHECK_EQ(c.tool("save_pipeline"), "{\"path\":\"" + file + "\"}");
    std::ofstream(file + "2") << "x";
    CHECK(contains(c.no("save_pipeline", "{\"path\":\"" + file + "2\"}"), "already"));
    c.tool("save_pipeline", "{\"path\":\"" + file + "2\",\"overwrite\":true}");
    const std::string opened = c.tool("open_pipeline", "{\"path\":\"" + file + "\"}");
    CHECK(opened.rfind("{\"path\":\"" + file + "\",\"modified\":false,\"graph\":{", 0) == 0 && contains(opened, "fakesink_5"));

    std::puts("-- clear, then the names begin again");
    CHECK(contains(c.edit(R"([{"op":"add_element","factory":"tee","id":"t"},{"op":"clear"},{"op":"add_element","factory":"tee"}])"), R"("created":["tee_0"])"));
    CHECK(contains(c.noEdit(R"([{"op":"add_element","factory":"tee","id":"t"},{"op":"clear"},{"op":"connect","src":"t","sink":"t"}])"), "no element named t"));

    std::puts("-- nobody waits: the next operation is not begun");
    int asked = 0;
    CHECK(contains(c.tool("edit_pipeline", R"({"operations":[{"op":"clear"},{"op":"clear"}]})", true, [&] { return ++asked > 1; }), "cancelled"));
    CHECK_EQ(c.session.graph().elements().size(), size_t{1});
}

void catalog() {
    std::puts("-- searching");
    Client c;
    c.engine.known.clear();
    auto knows = [&](const std::string& name, const std::string& klass, const std::string& caps = "") {
        c.engine.knows(name, "sink|<src");
        auto& info = c.engine.known[name];
        info.entry.klass = klass;
        info.padTemplates[0].caps = caps;
    };
    for (const char* name : {"testsrcbin", "nvtestsrc", "testsrc"}) knows(name, "Source/Video");
    knows("other", "Makes a TestSrc");
    knows("gpu", "Filter", "video/x-raw(memory:NVMM)");
    c.engine.known["testsrc"].entry.isSource = true;
    c.engine.known["nvtestsrc"].entry.isSink = true;
    auto found = [&](const std::string& arguments) {
        const auto v = json::parse(c.tool("search_elements", arguments));
        std::string names;
        for (const auto& e : v->find("elements")->items) names += e.find("factory")->text + " ";
        return names + v->find("total")->text;
    };
    CHECK_EQ(found(R"({"query":"TestSrc"})"), std::string("testsrc testsrcbin nvtestsrc other 4"));
    CHECK_EQ(found(R"({"query":"testsrc","limit":1})"), std::string("testsrc 4"));
    CHECK_EQ(found(R"({"query":"nothing"})"), std::string("0"));
    CHECK_EQ(found(R"({"query":"TEST.src-bin"})"), std::string("testsrcbin 1"));
    CHECK_EQ(found(R"({"role":"source"})"), std::string("testsrc 1"));
    CHECK_EQ(found(R"({"role":"sink"})"), std::string("nvtestsrc 1"));
    CHECK_EQ(found(R"({"role":"filter","query":"o"})"), std::string("other testsrcbin 2"));
    CHECK_EQ(found(R"({"caps":"memory:nvmm"})"), std::string("gpu 1"));
    CHECK_EQ(found("{}"), std::string("gpu nvtestsrc other testsrc testsrcbin 5"));
    CHECK(contains(c.tool("search_elements", "{}", true, [] { return true; }), "cancelled"));

    std::puts("-- looking at one");
    CHECK(c.tool("inspect_element", R"({"factory":"gpu"})").rfind(R"({"factory":"gpu",)", 0) == 0);
    CHECK_EQ(c.no("inspect_element", R"({"factory":"none"})"), std::string("inspect_element: factory none was not found"));
}

}  // namespace

int main() {
    protocol();
    arguments();
    document();
    catalog();
    return testing::finish("tools_test");
}
