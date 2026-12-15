// frames_test.cpp – a host program's frames, pause and parameters on a live pipeline.
#include <atomic>
#include <chrono>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <gst/gst.h>

#include "gst/pipeline/pipeline.h"
#include "testing/check.h"

using namespace gps;
using gps::testing::contains;
using model::Plan;

namespace {

const char* const kCaps = "application/x-test, n=(int)1";

Plan::Element el(const std::string& name, const std::string& factory, std::map<std::string, std::string> props = {}) {
    return {name, factory, std::move(props), {}};
}

Plan::Link ln(const std::string& src, const std::string& sink) { return {{src, "src", -1}, {sink, "sink"}, "", {}}; }

void wait(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

std::unique_ptr<gst::LivePipeline> make(const Plan& plan, const gst::Options& options) {
    auto r = gst::LivePipeline::create(plan, options);
    if (r.error) std::printf("   create: %s\n", r.error->message.c_str());
    CHECK(r.pipeline);
    return std::move(r.pipeline);
}

// Asks for the end until the pipeline took it, then waits for it: "eos", "error: ..." or "timeout".
std::string finish(gst::LivePipeline& p) {
    bool sent = false;
    for (int i = 0; i < 100; ++i) {
        if (!sent) sent = p.sendEos();
        if (auto e = p.pollBus(50)) {
            if (e->kind == gst::BusEvent::Kind::Eos) return "eos";
            if (e->kind == gst::BusEvent::Kind::Error) return "error: " + e->message;
        }
    }
    return "timeout";
}

struct Taken {
    std::mutex mutex;
    std::vector<std::string> data, caps;
    std::vector<std::uint64_t> pts;
    gst::FrameFn fn() {
        return [this](const gst::Frame& f) {
            std::lock_guard<std::mutex> lock(mutex);
            data.emplace_back(reinterpret_cast<const char*>(f.data), f.size);
            caps.push_back(f.caps);
            pts.push_back(f.ptsNs);
        };
    }
    size_t count() {
        std::lock_guard<std::mutex> lock(mutex);
        return data.size();
    }
};

std::optional<std::string> give(gst::LivePipeline& p, const std::string& text, std::uint64_t pts, const std::string& caps = "") {
    gst::Frame f;
    f.data = reinterpret_cast<const std::uint8_t*>(text.data());
    f.size = text.size();
    f.ptsNs = pts;
    f.caps = caps;
    return p.push("in", f);
}

}  // namespace

int main(int argc, char** argv) {
    gst_init(&argc, &argv);

    Plan filter;
    filter.elements = {el("id", "identity")};
    gst::Options open;
    open.hostPorts = {{"in", "id", "sink", false, "ANY"}, {"out", "id", "src", true, "ANY"}};

    // Twenty frames in, the same twenty out: bytes, times, caps; a format that changes on the way.
    {
        Taken taken;
        auto p = make(filter, open);
        CHECK(p->snapshot().freeSrcPads.empty());
        p->onFrame("out", taken.fn());
        CHECK(p->play());
        for (int i = 0; i < 20; ++i)
            CHECK(!give(*p, "frame" + std::to_string(i), i * 1000, i == 0 ? kCaps : i == 10 ? "application/x-test, n=(int)2" : ""));
        CHECK_EQ(finish(*p), std::string("eos"));  // asked for at once: nothing given is lost
        CHECK_EQ(taken.count(), size_t(20));
        for (size_t i = 0; i < taken.count(); ++i) {
            CHECK_EQ(taken.data[i], "frame" + std::to_string(i));
            CHECK_EQ(taken.pts[i], std::uint64_t(i * 1000));
            CHECK_EQ(taken.caps[i], std::string(i < 10 ? kCaps : "application/x-test, n=(int)2"));
        }
        // the names a host may look for
        std::string names;
        for (const auto& s : p->pads()) names += s.element + " ";
        CHECK(contains(names, "gps_appsrc_in ") && contains(names, "gps_fakesink_out "));
    }

    // What cannot be given, and why.
    {
        auto p = make(filter, open);
        CHECK(p->play());
        CHECK_EQ(give(*p, "x", 0, "video/x-raw, width=[1, 9]").value_or(""), std::string("the frame's caps are not one exact format: video/x-raw, width=[1, 9]"));
        CHECK_EQ(give(*p, "x", 0, "not caps!").value_or(""), std::string("the frame's caps are not one exact format: not caps!"));
        gst::Frame none;
        none.size = 4;
        CHECK_EQ(p->push("in", none).value_or(""), std::string("the frame has no data"));
        CHECK_EQ(p->push("nope", {}).value_or(""), std::string("unknown sink port: nope"));
        CHECK_EQ(p->push("out", {}).value_or(""), std::string("unknown sink port: out"));
        CHECK(!give(*p, "x", 0, kCaps));
        p->onFrame("nope", [](const gst::Frame&) {});  // nobody: no harm
        p->stop();
        CHECK(contains(give(*p, "x", 0).value_or(""), "push-buffer failed"));
    }

    // A port whose format is known needs none with the frames; an end without any frame is an end too.
    {
        gst::Options known = open;
        known.hostPorts[0].caps = kCaps;
        Taken taken;
        auto p = make(filter, known);
        p->onFrame("out", taken.fn());
        CHECK(p->play());
        CHECK(!give(*p, "x", 0));
        CHECK_EQ(finish(*p), std::string("eos"));
        CHECK_EQ(taken.count() == 1 ? taken.caps[0] : "none", std::string(kCaps));

        auto empty = make(filter, open);
        CHECK(empty->play());
        CHECK_EQ(finish(*empty), std::string("eos"));
    }

    // The host's frames beside a source of the pipeline's own: one end for both (v2 never ended).
    {
        Plan both = filter;
        both.elements.push_back(el("v", "videotestsrc", {{"is-live", "true"}}));
        both.elements.push_back(el("k", "fakesink"));
        both.links = {ln("v", "k")};
        auto p = make(both, open);
        CHECK(p->play());
        CHECK(!give(*p, "x", 0, kCaps));
        CHECK_EQ(finish(*p), std::string("eos"));
    }

    // Pause and go on; a parameter written and read while it plays; what is measured.
    {
        Plan live;
        live.elements = {el("v", "videotestsrc", {{"is-live", "true"}})};
        live.params = {{"look", "v", "pattern"}, {"name", "v", "nope"}};
        gst::Options o;
        o.meter = true;
        o.hostPorts = {{"out", "v", "src", true, ""}};
        Taken taken;
        auto p = make(live, o);
        p->onFrame("out", taken.fn());
        CHECK(p->play());
        for (int i = 0; i < 100 && taken.count() < 3; ++i) wait(20);
        CHECK(taken.count() >= 3);
        CHECK(p->pause());
        wait(150);
        const size_t paused = taken.count();
        wait(200);
        CHECK_EQ(taken.count(), paused);
        CHECK(p->play());
        for (int i = 0; i < 100 && taken.count() <= paused; ++i) wait(20);
        CHECK(taken.count() > paused);

        CHECK_EQ(p->param("look").value_or("?"), std::string("smpte"));
        CHECK(!p->setParam("look", "snow"));
        CHECK_EQ(p->param("look").value_or("?"), std::string("snow"));
        CHECK(contains(p->setParam("look", "nothing").value_or(""), "v.pattern: 'nothing' is not valid"));
        CHECK_EQ(p->param("look").value_or("?"), std::string("snow"));
        CHECK_EQ(p->setParam("nope", "1").value_or(""), std::string("unknown parameter: nope"));
        CHECK(!p->param("nope"));
        CHECK(!p->param("name"));  // its element has no such property

        const auto readings = p->readMeter();
        CHECK_EQ(readings.size(), size_t(1));  // the ports' ends are not the plan's
        if (!readings.empty()) CHECK_EQ(readings[0].element, std::string("v"));

        p->onFrame("out", {});  // nobody any more
        wait(100);
        const size_t quiet = taken.count();
        wait(150);
        CHECK_EQ(taken.count(), quiet);
    }

    // Two threads give to one port; the pipeline ends while a frame is being taken.
    {
        std::atomic<bool> inside{false};
        std::atomic<int> calls{0};
        auto p = make(filter, open);
        p->onFrame("out", [&](const gst::Frame&) {
            inside = true;
            ++calls;
            wait(60);
            inside = false;
        });
        CHECK(p->play());
        std::thread a([&] { for (int i = 0; i < 200; ++i) give(*p, "x", 0, kCaps); });
        std::thread b([&] { for (int i = 0; i < 200; ++i) give(*p, "x", 0, kCaps); });
        for (int i = 0; i < 100 && !inside; ++i) wait(10);
        CHECK(inside);
        p->stop();
        CHECK(!inside);
        const int before = calls;
        a.join();
        b.join();
        wait(100);
        CHECK_EQ(calls.load(), before);
    }

    return gps::testing::finish("frames_test");
}
