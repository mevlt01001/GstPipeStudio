// pipeline_test.cc – elements made, linked, played and ended, on stock
// GStreamer 1.20.
// SPDX-License-Identifier: MIT
#include "gst/pipeline/pipeline.h"

#include <unistd.h>

#include <cstdio>
#include <fstream>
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
using gps::testing::Contains;
using model::Plan;

namespace {

Plan::Element El(const std::string& name, const std::string& factory,
                 std::map<std::string, std::string> props = {},
                 std::map<std::string, int> request_src = {}) {
  return {name, factory, std::move(props), std::move(request_src)};
}

Plan::Link Ln(const std::string& src, const std::string& src_pad,
              const std::string& sink, const std::string& sink_pad,
              const std::string& caps = "",
              std::map<std::string, std::string> pad_props = {}) {
  return {*model::SrcFromText(src, src_pad),
          {sink, sink_pad},
          caps,
          std::move(pad_props)};
}

// Until EOS or an error, at most `ms`; returns "eos", "error: <message>" or
// "timeout".
std::string WaitForEnd(gst::LivePipeline& p, int ms) {
  for (int waited = 0; waited < ms; waited += 50) {
    if (auto e = p.PollBus(50)) {
      if (e->kind == gst::BusEvent::Kind::kEos) return "eos";
      if (e->kind == gst::BusEvent::Kind::kError) return "error: " + e->message;
    }
  }
  return "timeout";
}

std::string PlayToEnd(gst::LivePipeline& p, int ms = 10000) {
  p.Play();
  return WaitForEnd(p, ms);
}

// Asks for the end until the pipeline takes it; as PlayToEnd.
std::string End(gst::LivePipeline& p) {
  while (!p.SendEos()) p.PollBus(1);
  return WaitForEnd(p, 3000);
}

std::unique_ptr<gst::LivePipeline> Make(const Plan& plan,
                                        const gst::Options& options = {}) {
  auto r = gst::LivePipeline::Create(plan, options);
  if (r.error) std::printf("   create: %s\n", r.error->message.c_str());
  return std::move(r.pipeline);
}

std::string build_error(const Plan& plan, const gst::Options& options = {}) {
  auto r = gst::LivePipeline::Create(plan, options);
  return r.error ? r.error->element + "|" + r.error->message : "";
}

// A small WAV file to feed decodebin (its src pads are Sometimes pads).
std::string MakeWav(const std::string& path, const std::string& buffers = "5") {
  Plan p;
  p.elements = {El("a", "audiotestsrc", {{"num-buffers", buffers}}),
                El("w", "wavenc"), El("f", "filesink", {{"location", path}})};
  p.links = {Ln("a", "src", "w", "sink"), Ln("w", "src", "f", "sink")};
  auto pipe = Make(p);
  if (pipe) PlayToEnd(*pipe);
  return path;
}

}  // namespace

int main(int argc, char** argv) {
  gst_init(&argc, &argv);
  const std::string tmp = std::string(g_get_tmp_dir()) + "/gps-pipeline-" +
                          std::to_string(getpid());
  g_mkdir_with_parents(tmp.c_str(), 0700);

  // create_static_chain_and_eos
  {
    Plan p;
    p.elements = {El("v", "videotestsrc", {{"num-buffers", "5"}}),
                  El("c", "videoconvert"), El("k", "fakesink")};
    p.links = {Ln("v", "src", "c", "sink"), Ln("c", "src", "k", "sink")};
    auto pipe = Make(p);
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
    p.elements = {El("v", "videotestsrc"), El("k", "fakesink")};
    p.links = {Ln("v", "nope", "k", "sink")};
    auto pipe = Make(p);
    GPS_CHECK(pipe);
    if (pipe) {
      const auto s = pipe->snapshot();
      GPS_CHECK(s.missing_pads.size() == 1 &&
                model::DisplayName(s.missing_pads[0]) == "v.nope");
      GPS_CHECK(s.free_src_pads.size() == 1 &&
                model::DisplayName(s.free_src_pads[0]) == "v.src");
    }
  }

  // a pad whose element does not say which template it came from, under its
  // name and as files from before 1.0 name it
  for (const std::string pad : {"src", "src#0"}) {
    Plan p;
    p.elements = {El("v", "videotestsrc", {{"num-buffers", "5"}}),
                  El("s", "input-selector"), El("k", "fakesink")};
    p.links = {Ln("v", "src", "s", "sink_%u"), Ln("s", pad, "k", "sink")};
    auto pipe = Make(p);
    GPS_CHECK(pipe);
    if (pipe) {
      GPS_CHECK_EQ(PlayToEnd(*pipe), std::string("eos"));
      const auto s = pipe->snapshot();
      GPS_CHECK(!s.failure && s.missing_pads.empty() &&
                s.free_src_pads.empty());
    }
  }

  // unknown_factory_and_invalid_element_prop
  {
    Plan p;
    p.elements = {El("x", "no_such_factory_xyz")};
    GPS_CHECK(
        Contains(build_error(p), "x|There is no element no_such_factory_xyz"));
    p.elements = {El("a", "audiotestsrc", {{"volume", "5"}})};
    GPS_CHECK(
        Contains(build_error(p),
                 "a|a.volume: '5' is not valid, allowed range is 0 to 1"));
    p.elements = {El("q", "queue", {{"max-size-buffers", "-1"}})};
    GPS_CHECK(
        Contains(build_error(p), "q|q.max-size-buffers: '-1' is not valid"));
  }

  // param_override (run-time values win over the plan's, and are checked the
  // same way)
  {
    Plan p;
    p.elements = {El("v", "videotestsrc", {{"num-buffers", "1000000"}}),
                  El("k", "fakesink")};
    p.links = {Ln("v", "src", "k", "sink")};
    p.params = {{"frames", "v", "num-buffers"}};
    auto pipe = Make(p, {{{"frames", "3"}}});
    GPS_CHECK(pipe && PlayToEnd(*pipe, 5000) == "eos");
    GPS_CHECK(Contains(build_error(p, {{{"frames", "abc"}}}),
                       "v|v.num-buffers: 'abc' is not valid"));
    GPS_CHECK(
        Contains(build_error(p, {{{"nope", "1"}}}), "unknown parameter: nope"));
  }

  // request_src: tee with two planned branches, each a different pad
  {
    Plan p;
    p.elements = {El("v", "videotestsrc", {{"num-buffers", "5"}}),
                  El("t", "tee", {}, {{"src_%u", 2}}),
                  El("q1", "queue"),
                  El("q2", "queue"),
                  El("k1", "fakesink"),
                  El("k2", "fakesink")};
    p.links = {Ln("v", "src", "t", "sink"), Ln("t", "src_%u#0", "q1", "sink"),
               Ln("t", "src_%u#1", "q2", "sink"), Ln("q1", "src", "k1", "sink"),
               Ln("q2", "src", "k2", "sink")};
    auto pipe = Make(p);
    GPS_CHECK(pipe);
    if (pipe) {
      GPS_CHECK(pipe->snapshot().free_src_pads.empty());
      GPS_CHECK_EQ(PlayToEnd(*pipe), std::string("eos"));
    }
  }

  // request_sink_props_and_refusal_release
  {
    Plan p;
    p.elements = {El("a", "videotestsrc", {{"num-buffers", "3"}}),
                  El("b", "videotestsrc", {{"num-buffers", "3"}}),
                  El("mix", "compositor"), El("k", "fakesink")};
    p.links = {
        Ln("a", "src", "mix", "sink_%u", "video/x-raw,width=64,height=48",
           {{"xpos", "50"}}),
        Ln("b", "src", "mix", "sink_%u", "video/x-raw,width=64,height=48"),
        Ln("mix", "src", "k", "sink")};
    auto pipe = Make(p);
    GPS_CHECK(pipe && PlayToEnd(*pipe) == "eos");
    p.links[0].sink_pad_props = {{"xpos", "abc"}};
    GPS_CHECK(
        Contains(build_error(p), "mix|mix.sink_%u::xpos: 'abc' is not valid"));

    Plan bad;
    bad.elements = {El("s", "audiotestsrc"), El("mix", "compositor"),
                    El("k", "fakesink")};
    bad.links = {Ln("s", "src", "mix", "sink_%u"),
                 Ln("mix", "src", "k", "sink")};
    auto refused = Make(bad);
    GPS_CHECK(refused);
    if (refused) {
      const auto s = refused->snapshot();
      GPS_CHECK(s.refused_links.size() == 1 &&
                s.refused_links[0].reason ==
                    "s gives raw audio, but mix takes only raw video.");
      GPS_CHECK(s.free_src_pads.size() == 1 &&
                model::DisplayName(s.free_src_pads[0]) == "s.src");
    }
  }

  // sometimes_pads_dynamic_link_and_capsfilter_sync,
  // sometimes_pad_missing_on_no_more_pads
  {
    const std::string wav = MakeWav(tmp + "/a.wav");
    Plan p;
    p.elements = {El("f", "filesrc", {{"location", wav}}), El("d", "decodebin"),
                  El("c", "audioconvert"), El("k", "fakesink")};
    p.links = {Ln("f", "src", "d", "sink"),
               Ln("d", "src_%u#0", "c", "sink", "audio/x-raw"),
               Ln("c", "src", "k", "sink")};
    auto pipe = Make(p);
    GPS_CHECK(pipe && PlayToEnd(*pipe) == "eos");
    if (pipe) GPS_CHECK(pipe->snapshot().free_src_pads.empty());

    p.elements.push_back(El("k2", "fakesink"));
    p.links.push_back(Ln("d", "src_%u#1", "k2", "sink"));
    auto missing = Make(p);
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
    p.elements = {El("f", "filesrc", {{"location", "/nonexistent/x.avi"}}),
                  El("k", "fakesink")};
    p.links = {Ln("f", "src", "k", "sink")};
    auto pipe = Make(p);
    GPS_CHECK(pipe && PlayToEnd(*pipe).rfind("error: f: ", 0) == 0);

    Plan junk;  // text into decodebin: the error comes from its typefind
                // inside, and belongs to d
    junk.elements = {El("f", "filesrc", {{"location", "/etc/hostname"}}),
                     El("d", "decodebin"), El("k", "fakesink")};
    junk.links = {Ln("f", "src", "d", "sink"),
                  Ln("d", "src_%u#0", "k", "sink")};
    auto inner = Make(junk);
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
    p.elements = {El("u", "udpsrc", {{"port", "0"}}), El("k", "fakesink")};
    p.links = {Ln("u", "src", "k", "sink")};
    auto pipe = Make(p);
    GPS_CHECK(pipe);
    if (pipe) {
      pipe->Play();
      pipe->PollBus(100);
      GPS_CHECK(!pipe->SendEos());
    }
    Plan live;
    live.elements = {El("v", "videotestsrc", {{"is-live", "true"}}),
                     El("k", "fakesink")};
    live.links = {Ln("v", "src", "k", "sink")};
    auto lp = Make(live);
    GPS_CHECK(lp);
    if (lp) {
      lp->Play();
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

  // eos_while_starting: one input waits in its sink for the other, which gives
  // its first picture later; the end reaches both
  {
    Plan p;
    p.elements = {El("fast", "videotestsrc"), El("k1", "fakesink"),
                  El("slow", "videotestsrc"),
                  El("wait", "identity", {{"sleep-time", "500000"}}),
                  El("k2", "fakesink")};
    p.links = {Ln("fast", "src", "k1", "sink"),
               Ln("slow", "src", "wait", "sink"),
               Ln("wait", "src", "k2", "sink")};
    auto pipe = Make(p);
    GPS_CHECK(pipe);
    if (pipe) {
      pipe->Play();
      GPS_CHECK_EQ(End(*pipe), std::string("eos"));
    }
  }

  // eos_and_pause: a paused pipeline takes no end; one asked for right before a
  // pause comes when it plays again
  {
    Plan p;  // the sink keeps every picture until its time has come
    p.elements = {El("v", "videotestsrc"),
                  El("k", "fakesink", {{"sync", "true"}})};
    p.links = {Ln("v", "src", "k", "sink")};
    auto pipe = Make(p);
    GPS_CHECK(pipe);
    if (pipe) {
      pipe->Play();
      for (int i = 0; i < 10; ++i) pipe->PollBus(25);
      GPS_CHECK(pipe->Pause());
      GPS_CHECK(!pipe->SendEos());
      pipe->Play();
      GPS_CHECK(pipe->SendEos());
      GPS_CHECK(pipe->Pause());
      pipe->Play();
      GPS_CHECK_EQ(End(*pipe), std::string("eos"));
    }
  }

  // eos_and_stop: a source that the sinks hold up takes its end only while the
  // pipeline is closed; GStreamer aborted there, once in thousands of times
  {
    Plan p;
    p.elements = {El("v", "videotestsrc"), El("t", "tee"), El("a", "fakesink"),
                  El("b", "fakesink")};
    p.elements[1].request_src = {{"src_%u", 2}};
    p.links = {Ln("v", "src", "t", "sink"), Ln("t", "src_%u#0", "a", "sink"),
               Ln("t", "src_%u#1", "b", "sink")};
    double stops_ms = 0;
    for (int i = 0; i < 100; ++i) {
      auto pipe = Make(p);
      GPS_CHECK(pipe);
      if (!pipe) break;
      pipe->Play();
      while (!pipe->SendEos()) pipe->PollBus(1);
      pipe->PollBus(5);
      const gint64 began = g_get_monotonic_time();
      pipe->Stop();
      stops_ms += static_cast<double>(g_get_monotonic_time() - began) / 1000;
    }
    std::printf("   a stop took %.1f ms\n", stops_ms / 100);
    GPS_CHECK(stops_ms / 100 < 100);  // it does not wait for nothing
  }

  // read_and_stop: a file a demuxer reads pushes nothing itself. A stop does
  // not wait for it, it has ended once it was told, and it has begun with the
  // demuxer.
  {
    const std::string wav = MakeWav(tmp + "/long.wav", "2000");
    Plan p;
    p.elements = {El("f", "filesrc", {{"location", wav}}), El("w", "wavparse"),
                  El("k", "fakesink", {{"sync", "true"}})};
    p.links = {Ln("f", "src", "w", "sink"), Ln("w", "src", "k", "sink")};
    double stops_ms = 0;
    for (int i = 0; i < 10; ++i) {
      auto pipe = Make(p);
      GPS_CHECK(pipe);
      if (!pipe) break;
      pipe->Play();
      while (!pipe->SendEos()) pipe->PollBus(1);
      GPS_CHECK(pipe->ending().sources_ended);
      pipe->PollBus(5);
      const gint64 began = g_get_monotonic_time();
      pipe->Stop();
      stops_ms += static_cast<double>(g_get_monotonic_time() - began) / 1000;
    }
    std::printf("   a stop took %.1f ms\n", stops_ms / 10);
    GPS_CHECK(stops_ms / 10 < 100);

    // One that keeps what it gets until the end, as a slow encoder does.
    p.elements[2] = El("slow", "identity", {{"sleep-time", "5000"}});
    p.elements.push_back(El("keeps", "queue",
                            {{"min-threshold-buffers", "100000"},
                             {"max-size-buffers", "0"},
                             {"max-size-bytes", "0"},
                             {"max-size-time", "0"}}));
    p.elements.push_back(El("k", "fakesink"));
    p.links = {Ln("f", "src", "w", "sink"), Ln("w", "src", "slow", "sink"),
               Ln("slow", "src", "keeps", "sink"),
               Ln("keeps", "src", "k", "sink")};
    auto pipe = Make(p);
    GPS_CHECK(pipe && pipe->Play());
    bool sent = false;
    for (int i = 0; pipe && !sent && i < 100; ++i) {
      pipe->PollBus(10);
      sent = pipe->SendEos();
    }
    GPS_CHECK(sent && WaitForEnd(*pipe, 3000) == "eos");
    GPS_CHECK(pipe && pipe->ending().arrived > 0);
  }

  // eos_too_soon: asked for before anything came, it is not sent, and what goes
  // wrong afterwards is told as ever.
  {
    const std::string words = tmp + "/words.txt";
    std::ofstream(words) << std::string(4000, 'x');
    Plan p;
    p.elements = {El("f", "filesrc", {{"location", words}}),
                  El("d", "decodebin"), El("k", "fakesink")};
    p.links = {Ln("f", "src", "d", "sink"), Ln("d", "src_%u#0", "k", "sink")};
    auto pipe = Make(p);
    GPS_CHECK(pipe && !pipe->SendEos() && pipe->Play());
    if (pipe) pipe->SendEos();
    GPS_CHECK(pipe && Contains(WaitForEnd(*pipe, 3000), "error: d: "));
  }

  // given_up: with a source that is silent nobody can know which pads would
  // have come; with no source at all they are missing.
  for (const char* const first : {"appsrc", "queue"}) {
    Plan p;
    p.elements = {El("f", first), El("d", "decodebin"), El("k", "fakesink")};
    p.links = {Ln("f", "src", "d", "sink"), Ln("d", "src_%u#0", "k", "sink")};
    auto pipe = Make(p);
    GPS_CHECK(pipe && pipe->Play() && !pipe->SendEos());
    if (pipe) pipe->CheckMissing(/*nothing_came=*/true);
    GPS_CHECK_EQ(pipe ? pipe->snapshot().missing_pads.size() : 9,
                 size_t(first == std::string("queue") ? 1 : 0));
  }

  // begun_too_late: what a source gives after the end was refused does not
  // make the pads behind it missing. The queue here lets nothing through.
  {
    Plan p;
    p.elements = {
        El("f", "videotestsrc"),
        El("q", "queue",
           {{"max-size-buffers", "5"}, {"min-threshold-buffers", "9"}}),
        El("d", "decodebin"), El("k", "fakesink")};
    p.links = {Ln("f", "src", "q", "sink"), Ln("q", "src", "d", "sink"),
               Ln("d", "src_%u#0", "k", "sink")};
    auto pipe = Make(p);
    GPS_CHECK(pipe && !pipe->SendEos() && pipe->Play());
    const bool refused = pipe && !pipe->SendEos();
    usleep(100 * 1000);
    if (pipe) pipe->CheckMissing(/*nothing_came=*/true);
    GPS_CHECK_EQ(pipe ? pipe->snapshot().missing_pads.size() : 9,
                 size_t(refused ? 0 : 1));
  }

  // named_beside_numbered: a pad that a link asks for by its own name counts
  // among those of its kind.
  {
    Plan p;
    p.elements = {El("a", "audiotestsrc", {{"num-buffers", "5"}}),
                  El("b", "audiotestsrc", {{"num-buffers", "5"}}),
                  El("i", "interleave"),
                  El("d", "deinterleave"),
                  El("q", "queue"),
                  El("r", "queue"),
                  El("k", "fakesink"),
                  El("l", "fakesink")};
    p.links = {
        Ln("a", "src", "i", "sink_%u"),   Ln("b", "src", "i", "sink_%u"),
        Ln("i", "src", "d", "sink"),      Ln("d", "src_0#0", "q", "sink"),
        Ln("d", "src_%u#1", "r", "sink"), Ln("q", "src", "k", "sink"),
        Ln("r", "src", "l", "sink")};
    auto pipe = Make(p);
    GPS_CHECK(pipe && pipe->Play());
    GPS_CHECK_EQ(pipe ? WaitForEnd(*pipe, 3000) : "", "eos");
    if (pipe) pipe->CheckMissing();
    GPS_CHECK(pipe && pipe->snapshot().missing_pads.empty());
  }

  // paused_as_it_starts: just as the first picture comes GStreamer can lose
  // that the start is done; it goes on all the same.
  {
    Plan p;
    p.elements = {El("v", "videotestsrc", {{"num-buffers", "3"}}),
                  El("k", "fakesink")};
    p.links = {Ln("v", "src", "k", "sink")};
    std::string end = "eos";
    for (int i = 0; i < 300 && end == "eos"; ++i) {
      auto pipe = Make(p);
      if (!pipe) break;
      pipe->Play();
      usleep(300);
      pipe->Pause();
      pipe->Play();
      end = WaitForEnd(*pipe, 3000);
    }
    GPS_CHECK_EQ(end, "eos");
  }

  // ended_as_a_pad_comes: the source takes its end while what it gave makes a
  // link; neither waits for the other.
  {
    const std::string film = tmp + "/two_sounds.mkv";
    Plan make;
    make.elements = {El("a", "audiotestsrc", {{"num-buffers", "200"}}),
                     El("b", "audiotestsrc", {{"num-buffers", "200"}}),
                     El("m", "matroskamux"),
                     El("k", "filesink", {{"location", film}})};
    make.links = {Ln("a", "src", "m", "audio_%u"),
                  Ln("b", "src", "m", "audio_%u"), Ln("m", "src", "k", "sink")};
    auto maker = Make(make);
    GPS_CHECK(maker && maker->Play());
    GPS_CHECK_EQ(maker ? WaitForEnd(*maker, 5000) : "", "eos");
    maker.reset();
    Plan p;
    p.elements = {El("f", "filesrc", {{"location", film}}),
                  El("q", "queue"),
                  El("d", "matroskademux"),
                  El("r", "queue"),
                  El("s", "queue"),
                  El("k", "fakesink"),
                  El("l", "fakesink")};
    p.links = {
        Ln("f", "src", "q", "sink"),        Ln("q", "src", "d", "sink"),
        Ln("d", "audio_%u#0", "r", "sink"), Ln("d", "audio_%u#1", "s", "sink"),
        Ln("r", "src", "k", "sink"),        Ln("s", "src", "l", "sink")};
    int ended = 0;
    for (int i = 0; i < 300; ++i) {
      auto pipe = Make(p);
      if (!pipe) break;
      pipe->Play();
      usleep(static_cast<unsigned>(i % 10) * 50);
      pipe->SendEos();
      if (WaitForEnd(*pipe, 3000) != "timeout") ++ended;
    }
    GPS_CHECK_EQ(ended, 300);
  }

  // eos_twice: who asks again changes nothing
  {
    Plan p;
    p.elements = {El("v", "videotestsrc"), El("k", "fakesink")};
    p.links = {Ln("v", "src", "k", "sink")};
    for (int i = 0; i < 100; ++i) {
      auto pipe = Make(p);
      GPS_CHECK(pipe);
      if (!pipe) break;
      pipe->Play();
      while (!pipe->SendEos()) pipe->PollBus(1);
      GPS_CHECK_EQ(End(*pipe), std::string("eos"));
    }
  }

  // request_sinks_in_link_order: Sometimes pads that come late or early do not
  // decide which sink pad they get
  {
    Plan p;
    p.elements = {El("slow", "videotestsrc", {{"num-buffers", "3"}}),
                  El("wait", "identity", {{"sleep-time", "300000"}}),
                  El("d1", "decodebin"),
                  El("fast", "videotestsrc", {{"num-buffers", "3"}}),
                  El("d2", "decodebin"),
                  El("mix", "compositor"),
                  El("k", "fakesink")};
    p.links = {
        Ln("slow", "src", "wait", "sink", "video/x-raw,width=64,height=64"),
        Ln("wait", "src", "d1", "sink"),
        Ln("fast", "src", "d2", "sink", "video/x-raw,width=32,height=32"),
        Ln("d1", "src_%u#0", "mix", "sink_%u"),
        Ln("d2", "src_%u#0", "mix", "sink_%u"),
        Ln("mix", "src", "k", "sink")};
    auto pipe = Make(p);
    GPS_CHECK(pipe && PlayToEnd(*pipe) == "eos");
    std::string widths;
    for (const auto& pad : pipe->pads()) {
      if (pad.element == "mix" && !pad.is_src) {
        widths += pad.pad +
                  (Contains(pad.caps, "width=(int)64") ? " slow " : " fast ");
      }
    }
    GPS_CHECK_EQ(widths, std::string("sink_0 slow sink_1 fast "));
  }

  // repeated_lifecycle_no_leaks: the same plan twice in one process gives the
  // same result
  {
    Plan p;
    p.elements = {El("v", "videotestsrc", {{"num-buffers", "2"}}),
                  El("k", "fakesink")};
    p.links = {Ln("v", "src", "k", "sink")};
    for (int i = 0; i < 3; ++i) {
      auto pipe = Make(p);
      GPS_CHECK(pipe && PlayToEnd(*pipe) == "eos");
      if (pipe) pipe->Stop(), pipe->Stop();  // idempotent
    }
  }

  std::remove((tmp + "/a.wav").c_str());
  rmdir(tmp.c_str());
  return gps::testing::Finish("pipeline_test");
}
