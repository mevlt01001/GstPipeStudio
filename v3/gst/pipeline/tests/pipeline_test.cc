// pipeline_test.cc – the step-1 [1] cases of docs/v3/step1-gst-pipeline.md §5,
// on stock GStreamer 1.20.
// SPDX-License-Identifier: MIT
#include "gst/pipeline/pipeline.h"

#include <unistd.h>

#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <utility>

#include <gst/gst.h>

#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "testing/check.h"

namespace gst = gps::gst;
namespace model = gps::model;
using gps::testing::contains;
using model::Plan;

namespace {

Plan::Element el(const std::string& name, const std::string& factory,
                 std::map<std::string, std::string> props = {},
                 std::map<std::string, int> request_src = {}) {
  return {name, factory, std::move(props), std::move(request_src)};
}

Plan::Link ln(const std::string& src, const std::string& src_pad,
              const std::string& sink, const std::string& sink_pad,
              const std::string& caps = "",
              std::map<std::string, std::string> pad_props = {}) {
  return {*model::SrcFromText(src, src_pad),
          {sink, sink_pad},
          caps,
          std::move(pad_props)};
}

// Plays until EOS or an error, at most `ms`; returns "eos", "error: <message>"
// or "timeout".
std::string PlayToEnd(gst::LivePipeline& p, int ms = 10000) {
  p.play();
  for (int waited = 0; waited < ms; waited += 50) {
    if (auto e = p.PollBus(50)) {
      if (e->kind == gst::BusEvent::Kind::kEos) return "eos";
      if (e->kind == gst::BusEvent::Kind::kError) return "error: " + e->message;
    }
  }
  return "timeout";
}

std::unique_ptr<gst::LivePipeline> make(const Plan& plan,
                                        const gst::Options& options = {}) {
  auto r = gst::LivePipeline::create(plan, options);
  if (r.error) std::printf("   create: %s\n", r.error->message.c_str());
  return std::move(r.pipeline);
}

std::string build_error(const Plan& plan, const gst::Options& options = {}) {
  auto r = gst::LivePipeline::create(plan, options);
  return r.error ? r.error->element + "|" + r.error->message : "";
}

// A small WAV file to feed decodebin (its src pads are Sometimes pads).
std::string MakeWav(const std::string& path) {
  Plan p;
  p.elements = {el("a", "audiotestsrc", {{"num-buffers", "5"}}),
                el("w", "wavenc"), el("f", "filesink", {{"location", path}})};
  p.links = {ln("a", "src", "w", "sink"), ln("w", "src", "f", "sink")};
  auto pipe = make(p);
  if (pipe) PlayToEnd(*pipe);
  return path;
}

}  // namespace

int main(int argc, char** argv) {
  gst_init(&argc, &argv);
  const std::string tmp = std::string(g_get_tmp_dir()) + "/gps-v3-pipeline-" +
                          std::to_string(getpid());
  g_mkdir_with_parents(tmp.c_str(), 0700);

  // create_static_chain_and_eos
  {
    Plan p;
    p.elements = {el("v", "videotestsrc", {{"num-buffers", "5"}}),
                  el("c", "videoconvert"), el("k", "fakesink")};
    p.links = {ln("v", "src", "c", "sink"), ln("c", "src", "k", "sink")};
    auto pipe = make(p);
    GPS_CHECK(pipe);
    if (pipe) {
      GPS_CHECK_EQ(PlayToEnd(*pipe), std::string("eos"));
      const auto s = pipe->snapshot();
      GPS_CHECK(!s.failure && s.missing_pads.empty() &&
                s.free_src_pads.empty() && s.refused_links.empty());
    }
  }

  // always_pad_missing_detected_at_create; a free pad is recorded, not ended
  {
    Plan p;
    p.elements = {el("v", "videotestsrc"), el("k", "fakesink")};
    p.links = {ln("v", "nope", "k", "sink")};
    auto pipe = make(p);
    GPS_CHECK(pipe);
    if (pipe) {
      const auto s = pipe->snapshot();
      GPS_CHECK(s.missing_pads.size() == 1 &&
                model::DisplayName(s.missing_pads[0]) == "v.nope");
      GPS_CHECK(s.free_src_pads.size() == 1 &&
                model::DisplayName(s.free_src_pads[0]) == "v.src");
    }
  }

  // unknown_factory_and_invalid_element_prop
  {
    Plan p;
    p.elements = {el("x", "no_such_factory_xyz")};
    GPS_CHECK(contains(build_error(p),
                       "x|x: element 'no_such_factory_xyz' was not found"));
    p.elements = {el("a", "audiotestsrc", {{"volume", "5"}})};
    GPS_CHECK(
        contains(build_error(p),
                 "a|a.volume: '5' is not valid, allowed range is 0 to 1"));
    p.elements = {el("q", "queue", {{"max-size-buffers", "-1"}})};
    GPS_CHECK(
        contains(build_error(p), "q|q.max-size-buffers: '-1' is not valid"));
  }

  // param_override (run-time values win over the plan's, and are checked the
  // same way)
  {
    Plan p;
    p.elements = {el("v", "videotestsrc", {{"num-buffers", "1000000"}}),
                  el("k", "fakesink")};
    p.links = {ln("v", "src", "k", "sink")};
    p.params = {{"frames", "v", "num-buffers"}};
    auto pipe = make(p, {{{"frames", "3"}}});
    GPS_CHECK(pipe && PlayToEnd(*pipe, 5000) == "eos");
    GPS_CHECK(contains(build_error(p, {{{"frames", "abc"}}}),
                       "v|v.num-buffers: 'abc' is not valid"));
    GPS_CHECK(
        contains(build_error(p, {{{"nope", "1"}}}), "unknown parameter: nope"));
  }

  // request_src: tee with two planned branches, each a different pad
  {
    Plan p;
    p.elements = {el("v", "videotestsrc", {{"num-buffers", "5"}}),
                  el("t", "tee", {}, {{"src_%u", 2}}),
                  el("q1", "queue"),
                  el("q2", "queue"),
                  el("k1", "fakesink"),
                  el("k2", "fakesink")};
    p.links = {ln("v", "src", "t", "sink"), ln("t", "src_%u#0", "q1", "sink"),
               ln("t", "src_%u#1", "q2", "sink"), ln("q1", "src", "k1", "sink"),
               ln("q2", "src", "k2", "sink")};
    auto pipe = make(p);
    GPS_CHECK(pipe);
    if (pipe) {
      GPS_CHECK(pipe->snapshot().free_src_pads.empty());
      GPS_CHECK_EQ(PlayToEnd(*pipe), std::string("eos"));
    }
  }

  // request_sink_props_and_refusal_release
  {
    Plan p;
    p.elements = {el("a", "videotestsrc", {{"num-buffers", "3"}}),
                  el("b", "videotestsrc", {{"num-buffers", "3"}}),
                  el("mix", "compositor"), el("k", "fakesink")};
    p.links = {
        ln("a", "src", "mix", "sink_%u", "video/x-raw,width=64,height=48",
           {{"xpos", "50"}}),
        ln("b", "src", "mix", "sink_%u", "video/x-raw,width=64,height=48"),
        ln("mix", "src", "k", "sink")};
    auto pipe = make(p);
    GPS_CHECK(pipe && PlayToEnd(*pipe) == "eos");
    p.links[0].sink_pad_props = {{"xpos", "abc"}};
    GPS_CHECK(
        contains(build_error(p), "mix|mix.sink_%u::xpos: 'abc' is not valid"));

    Plan bad;
    bad.elements = {el("s", "audiotestsrc"), el("mix", "compositor"),
                    el("k", "fakesink")};
    bad.links = {ln("s", "src", "mix", "sink_%u"),
                 ln("mix", "src", "k", "sink")};
    auto refused = make(bad);
    GPS_CHECK(refused);
    if (refused) {
      const auto s = refused->snapshot();
      GPS_CHECK(s.refused_links.size() == 1 &&
                contains(s.refused_links[0].reason, "caps do not match"));
      GPS_CHECK(s.free_src_pads.size() == 1 &&
                model::DisplayName(s.free_src_pads[0]) == "s.src");
    }
  }

  // sometimes_pads_dynamic_link_and_capsfilter_sync,
  // sometimes_pad_missing_on_no_more_pads
  {
    const std::string wav = MakeWav(tmp + "/a.wav");
    Plan p;
    p.elements = {el("f", "filesrc", {{"location", wav}}), el("d", "decodebin"),
                  el("c", "audioconvert"), el("k", "fakesink")};
    p.links = {ln("f", "src", "d", "sink"),
               ln("d", "src_%u#0", "c", "sink", "audio/x-raw"),
               ln("c", "src", "k", "sink")};
    auto pipe = make(p);
    GPS_CHECK(pipe && PlayToEnd(*pipe) == "eos");
    if (pipe) GPS_CHECK(pipe->snapshot().free_src_pads.empty());

    p.elements.push_back(el("k2", "fakesink"));
    p.links.push_back(ln("d", "src_%u#1", "k2", "sink"));
    auto missing = make(p);
    GPS_CHECK(missing);
    if (missing) {
      PlayToEnd(*missing, 3000);
      missing->CheckMissing();
      const auto s = missing->snapshot();
      GPS_CHECK(s.missing_pads.size() == 1 &&
                model::DisplayName(s.missing_pads[0]) == "d.src_%u#1");
    }
  }

  // error_attribution: a runtime error names the plan element, also for a child
  // inside a bin
  {
    Plan p;
    p.elements = {el("f", "filesrc", {{"location", "/nonexistent/x.avi"}}),
                  el("k", "fakesink")};
    p.links = {ln("f", "src", "k", "sink")};
    auto pipe = make(p);
    GPS_CHECK(pipe && PlayToEnd(*pipe).rfind("error: f: ", 0) == 0);

    Plan junk;  // text into decodebin: the error comes from its typefind
                // inside, and belongs to d
    junk.elements = {el("f", "filesrc", {{"location", "/etc/hostname"}}),
                     el("d", "decodebin"), el("k", "fakesink")};
    junk.links = {ln("f", "src", "d", "sink"),
                  ln("d", "src_%u#0", "k", "sink")};
    auto inner = make(junk);
    const std::string r = inner ? PlayToEnd(*inner) : "";
    GPS_CHECK(r.rfind("error: d: ", 0) == 0);
    if (r.rfind("error: d: ", 0) != 0) {
      std::printf("   nested: %s\n", r.c_str());
    }
  }

  // live_detection_and_async_eos_guard: no EOS into a pipeline that never
  // started, and no block
  {
    Plan p;
    p.elements = {el("u", "udpsrc", {{"port", "0"}}), el("k", "fakesink")};
    p.links = {ln("u", "src", "k", "sink")};
    auto pipe = make(p);
    GPS_CHECK(pipe);
    if (pipe) {
      pipe->play();
      pipe->PollBus(100);
      GPS_CHECK(!pipe->SendEos());
    }
    Plan live;
    live.elements = {el("v", "videotestsrc", {{"is-live", "true"}}),
                     el("k", "fakesink")};
    live.links = {ln("v", "src", "k", "sink")};
    auto lp = make(live);
    GPS_CHECK(lp);
    if (lp) {
      lp->play();
      for (int i = 0; i < 20; ++i) {
        lp->PollBus(
            25);  // half a second to start; ASYNC_DONE comes before PLAYING
      }
      GPS_CHECK(lp->SendEos());
      bool eos = false;
      for (int i = 0; i < 40 && !eos; ++i) {
        auto e = lp->PollBus(50);
        eos = e && e->kind == gst::BusEvent::Kind::kEos;
      }
      GPS_CHECK(eos);
    }
  }

  // request_sinks_in_link_order: Sometimes pads that come late or early do not
  // decide which sink pad they get
  {
    Plan p;
    p.elements = {el("slow", "videotestsrc", {{"num-buffers", "3"}}),
                  el("wait", "identity", {{"sleep-time", "300000"}}),
                  el("d1", "decodebin"),
                  el("fast", "videotestsrc", {{"num-buffers", "3"}}),
                  el("d2", "decodebin"),
                  el("mix", "compositor"),
                  el("k", "fakesink")};
    p.links = {
        ln("slow", "src", "wait", "sink", "video/x-raw,width=64,height=64"),
        ln("wait", "src", "d1", "sink"),
        ln("fast", "src", "d2", "sink", "video/x-raw,width=32,height=32"),
        ln("d1", "src_%u#0", "mix", "sink_%u"),
        ln("d2", "src_%u#0", "mix", "sink_%u"),
        ln("mix", "src", "k", "sink")};
    auto pipe = make(p);
    GPS_CHECK(pipe && PlayToEnd(*pipe) == "eos");
    std::string widths;
    for (const auto& pad : pipe->pads()) {
      if (pad.element == "mix" && !pad.is_src) {
        widths += pad.pad +
                  (contains(pad.caps, "width=(int)64") ? " slow " : " fast ");
      }
    }
    GPS_CHECK_EQ(widths, std::string("sink_0 slow sink_1 fast "));
  }

  // repeated_lifecycle_no_leaks: the same plan twice in one process gives the
  // same result
  {
    Plan p;
    p.elements = {el("v", "videotestsrc", {{"num-buffers", "2"}}),
                  el("k", "fakesink")};
    p.links = {ln("v", "src", "k", "sink")};
    for (int i = 0; i < 3; ++i) {
      auto pipe = make(p);
      GPS_CHECK(pipe && PlayToEnd(*pipe) == "eos");
      if (pipe) pipe->stop(), pipe->stop();  // idempotent
    }
  }

  std::remove((tmp + "/a.wav").c_str());
  rmdir(tmp.c_str());
  return gps::testing::finish("pipeline_test");
}
