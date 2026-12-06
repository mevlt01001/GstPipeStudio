// local_test.cpp – the engine's run contract (docs/v3/step1-engine-core.md §12), on the engine in this process.
// Every engine (engine.supervisor in step 2) must pass the same cases.
#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <thread>

#include <gst/gst.h>

#include "engine/local/local.h"
#include "testing/check.h"

using namespace gps;
using End = engine::RunResult::End;
using gps::testing::contains;
using model::Plan;

namespace {

struct Collect : engine::RunObserver {
    std::vector<std::string> lines;
    bool done = false;
    void log(const std::string& line) override { lines.push_back(line); }
    void finished(const engine::RunResult&) override { done = true; }
};

Plan::Element el(const std::string& name, const std::string& factory, std::map<std::string, std::string> props = {},
                 std::map<std::string, int> requestSrc = {}) {
    return {name, factory, std::move(props), std::move(requestSrc)};
}

Plan::Link ln(const std::string& src, const std::string& srcPad, const std::string& sink, const std::string& sinkPad,
              const std::string& caps = "", std::map<std::string, std::string> padProps = {}) {
    return {*model::srcFromText(src, srcPad), {sink, sinkPad}, caps, std::move(padProps)};
}

engine::RunResult run(const Plan& plan, const model::ParamValues& values = {}, long timeoutMs = 0) {
    engine::LocalEngine e;
    auto observer = std::make_shared<Collect>();
    auto handle = e.run(plan, values, {timeoutMs}, observer);
    const auto r = handle.wait();
    CHECK(observer->done);
    return r;
}

const char* name(End e) {
    switch (e) {
        case End::Eos: return "eos";
        case End::Interrupted: return "interrupted";
        case End::Timeout: return "timeout";
        case End::Error: return "error";
        case End::Refused: return "refused";
    }
    return "?";
}

long fileSize(const std::string& path) {
    struct stat s {};
    return stat(path.c_str(), &s) == 0 ? static_cast<long>(s.st_size) : -1;
}

const std::string kCaps = "video/x-raw, format=(string)I420, width=(int)16, height=(int)16";
const long kFrame = 16 * 16 * 3 / 2;

Plan recorder(const std::string& out, const std::string& frames, bool live = false) {
    Plan p;
    p.elements = {el("src", "videotestsrc", {{"num-buffers", frames}, {"is-live", live ? "true" : "false"}}), el("out", "filesink", {{"location", out}})};
    p.links = {ln("src", "src", "out", "sink", kCaps)};
    p.params = {{"frames", "src", "num-buffers"}, {"pattern", "src", "pattern"}};
    return p;
}

}  // namespace

int main(int argc, char** argv) {
    gst_init(&argc, &argv);
    const std::string tmp = std::string(g_get_tmp_dir()) + "/gps-v3-local-" + std::to_string(getpid());
    g_mkdir_with_parents(tmp.c_str(), 0700);
    const std::string out = tmp + "/a.raw";

    // run_eos: the plan's own values are used
    auto r = run(recorder(out, "3"));
    CHECK_EQ(std::string(name(r.end)), std::string("eos"));
    CHECK_EQ(r.message, std::string(""));
    CHECK_EQ(fileSize(out), 3 * kFrame);

    // run_param: a run-time value wins; run_bad_value: refused with v2's text
    r = run(recorder(out, "1000000"), {{"frames", "5"}, {"pattern", "ball"}});
    CHECK(r.end == End::Eos && fileSize(out) == 5 * kFrame);
    r = run(recorder(out, "3"), {{"frames", "abc"}});
    CHECK(r.end == End::Error && contains(r.message, "src.num-buffers: 'abc' is not valid, ") && r.element == "src");
    r = run(recorder(out, "3"), {{"nope", "1"}});
    CHECK(r.end == End::Error && contains(r.message, "unknown parameter: nope"));

    // run_stop: a live run stopped ends as interrupted, quickly, with whole frames in the file
    {
        engine::LocalEngine e;
        auto observer = std::make_shared<Collect>();
        auto handle = e.run(recorder(out, "-1", true), {}, {}, observer);
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        const auto begin = std::chrono::steady_clock::now();
        handle.stop();
        r = handle.wait();
        const double took = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
        CHECK_EQ(std::string(name(r.end)), std::string("interrupted"));
        CHECK(took < 2000);
        CHECK(fileSize(out) > 0 && fileSize(out) % kFrame == 0);
        CHECK(!observer->lines.empty());
    }

    // run_timeout
    r = run(recorder(out, "-1", true), {}, 700);
    CHECK_EQ(std::string(name(r.end)), std::string("timeout"));
    CHECK(r.ms >= 700 && r.ms < 4000);

    // stop_during_async: a live source that never delivers: no EOS is sent, the run still ends at once
    {
        Plan p;
        p.elements = {el("u", "udpsrc", {{"port", "0"}}), el("k", "fakesink")};
        p.links = {ln("u", "src", "k", "sink")};
        r = run(p, {}, 300);
        CHECK_EQ(std::string(name(r.end)), std::string("timeout"));
        CHECK(r.ms < 1500);
    }

    // run_unknown_factory
    {
        Plan p;
        p.elements = {el("x", "no_such_factory_xyz")};
        r = run(p);
        CHECK(r.end == End::Error && r.element == "x" && contains(r.message, "was not found"));
    }

    // run_free_src, run_link_refused
    {
        Plan p;
        p.elements = {el("v", "videotestsrc", {{"num-buffers", "3"}}), el("c", "videoconvert")};
        p.links = {ln("v", "src", "c", "sink")};
        r = run(p);
        CHECK(r.end == End::Refused && contains(r.message, "c.src"));
        p.elements = {el("a", "audiotestsrc", {{"num-buffers", "3"}}), el("k", "fakesink")};
        p.links = {ln("a", "src", "k", "sink", "video/x-raw")};
        r = run(p);
        CHECK(r.end == End::Refused && contains(r.message, "a.src -> k.sink was refused"));
    }

    // run_request_pads, run_sinkpad_props
    {
        Plan p;
        p.elements = {el("v", "videotestsrc", {{"num-buffers", "3"}}), el("t", "tee", {}, {{"src_%u", 2}}), el("q1", "queue"),
                      el("q2", "queue"), el("mix", "compositor"), el("k", "fakesink")};
        p.links = {ln("v", "src", "t", "sink"), ln("t", "src_%u#0", "q1", "sink"), ln("t", "src_%u#1", "q2", "sink"),
                   ln("q1", "src", "mix", "sink_%u", "", {{"xpos", "20"}}), ln("q2", "src", "mix", "sink_%u"), ln("mix", "src", "k", "sink")};
        r = run(p);
        CHECK_EQ(std::string(name(r.end)), std::string("eos"));
        p.links[3].sinkPadProps = {{"xpos", "wide"}};
        r = run(p);
        CHECK(r.end == End::Error && contains(r.message, "mix.sink_%u::xpos: 'wide' is not valid"));
    }

    // run_sometimes_pad, run_missing_sometimes
    {
        const std::string wav = tmp + "/a.wav";
        Plan w;
        w.elements = {el("a", "audiotestsrc", {{"num-buffers", "5"}}), el("e", "wavenc"), el("f", "filesink", {{"location", wav}})};
        w.links = {ln("a", "src", "e", "sink"), ln("e", "src", "f", "sink")};
        CHECK(run(w).end == End::Eos);

        Plan p;
        p.elements = {el("f", "filesrc", {{"location", wav}}), el("dm", "decodebin"), el("k", "fakesink")};
        p.links = {ln("f", "src", "dm", "sink"), ln("dm", "src_%u#0", "k", "sink")};
        r = run(p);
        CHECK_EQ(std::string(name(r.end)), std::string("eos"));
        p.elements.push_back(el("k2", "fakesink"));
        p.links.push_back(ln("dm", "src_%u#1", "k2", "sink"));
        r = run(p, {}, 5000);
        CHECK(r.end == End::Error && contains(r.message, "dm.src_%u#1") && r.element == "dm");
        if (!contains(r.message, "dm.src_%u#1")) std::printf("   missing: %s %s\n", name(r.end), r.message.c_str());
        std::remove(wav.c_str());
    }

    // run_error_attribution
    {
        Plan p;
        p.elements = {el("file", "filesrc", {{"location", "/nonexistent/x.avi"}}), el("k", "fakesink")};
        p.links = {ln("file", "src", "k", "sink")};
        r = run(p);
        CHECK(r.end == End::Error && r.message.rfind("file: ", 0) == 0 && r.element == "file");
    }

    std::remove(out.c_str());
    rmdir(tmp.c_str());
    return gps::testing::finish("local_test");
}
