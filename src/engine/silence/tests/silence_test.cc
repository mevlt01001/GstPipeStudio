// silence_test.cc – who is named when a check waited in vain, and what is
// asked, for pads that passed this and that.
// SPDX-License-Identifier: MIT
#include "engine/silence/silence.h"

#include <cstdint>
#include <cstdio>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "engine/api/api.h"
#include "gst/pipeline/pipeline.h"
#include "model/catalog/catalog.h"
#include "model/plan/plan.h"
#include "testing/check.h"

namespace {

namespace engine = gps::engine;
using gps::gst::PadState;
using gps::model::FactoryEntry;
using gps::model::Plan;

FactoryEntry Factory(const std::string& name, const std::string& klass,
                     bool is_source) {
  FactoryEntry f;
  f.factory = name;
  f.klass = klass;
  f.is_source = is_source;
  return f;
}
const std::vector<FactoryEntry>& Factories() {
  static const std::vector<FactoryEntry> kAll{
      Factory("rtspsrc", "Source/Network", true),
      Factory("udpsrc", "Source/Network", true),
      Factory("rtmpsrc", "Source/File", true),
      Factory("v4l2src", "Source/Video", true),
      Factory("filesrc", "Source/File", true),
      Factory("mux", "Codec/Muxer", false),
      Factory("work", "Filter", false)};
  return kAll;
}

Plan::Element El(const std::string& name, const std::string& factory,
                 std::map<std::string, std::string> props = {}) {
  Plan::Element e;
  e.name = name;
  e.factory = factory;
  e.props = std::move(props);
  return e;
}

// "a", "b": from a's src to b's sink.
struct Case {
  Plan plan;
  std::vector<PadState> pads;
  void Link(const std::string& from, const std::string& to) {
    plan.links.push_back({{from, "src", -1}, {to, "sink"}, "", {}});
  }
  void Pad(const std::string& element, const std::string& pad, bool is_src,
           std::int64_t passed, const std::string& caps = "") {
    PadState p;
    p.element = element;
    p.pad = pad;
    p.is_src = is_src;
    p.linked = true;
    p.passed = passed;
    p.caps = caps;
    pads.push_back(p);
  }
  engine::Silence Ask(std::int64_t ms = 10000) const {
    return engine::SilenceOf(plan, pads, Factories(), ms);
  }
};

void Says(const engine::Silence& s, const std::string& element,
          const std::string& message) {
  GPS_CHECK_EQ(s.element, element);
  GPS_CHECK_EQ(s.message, message);
}

// How long a run says it has waited, 6 seconds after its first sample. Each:
// how many buffers came in and went out in the first sample, and in each later
// one.
struct Went {
  std::string element;
  std::uint64_t in, out, then_in, then_out;
};
std::optional<std::int64_t> WaitedIn(const Plan& plan,
                                     const std::vector<Went>& all) {
  engine::SilenceWatch watch(plan);
  std::optional<std::int64_t> waited;
  for (int i = 0; i <= 24; ++i) {
    engine::MetricsSample sample;
    sample.elapsed_ms = 250 * (i + 1);
    for (const Went& w : all) {
      engine::ElementMetrics m;
      m.element = w.element;
      m.input_buffers = i == 0 ? w.in : w.then_in;
      m.output_buffers = i == 0 ? w.out : w.then_out;
      sample.elements.push_back(m);
    }
    waited = watch.Waited(sample);
    if (i < 20) GPS_CHECK(!waited);
  }
  return waited;
}

void WhenARunIsAsked() {
  Case c;
  c.plan.elements = {El("s", "videotestsrc"), El("t", "tee"), El("x", "work"),
                     El("y", "work")};
  c.Link("s", "t"), c.Link("t", "x"), c.Link("t", "y");
  // The first picture fills x, which waits for y.
  GPS_CHECK(WaitedIn(c.plan, {{"s", 0, 1, 0, 0},
                              {"t", 1, 1, 0, 0},
                              {"x", 1, 0, 0, 0},
                              {"y", 0, 0, 0, 0}}) == 6000);
  // All goes; and all went, for a while.
  GPS_CHECK(!WaitedIn(c.plan, {{"s", 0, 8, 0, 8},
                               {"t", 8, 16, 8, 16},
                               {"x", 8, 0, 8, 0},
                               {"y", 8, 0, 8, 0}}));
  GPS_CHECK(!WaitedIn(c.plan, {{"s", 0, 8, 0, 0},
                               {"t", 8, 16, 0, 0},
                               {"x", 8, 0, 0, 0},
                               {"y", 8, 0, 0, 0}}));
  // A source that is silent beside one that is not; an element that keeps all,
  // but for a valve that was closed.
  c.plan.elements = {El("s", "udpsrc"), El("k", "work"), El("s2", "udpsrc"),
                     El("v", "valve"), El("k2", "work")};
  c.plan.links.clear();
  c.Link("s", "k"), c.Link("s2", "v"), c.Link("v", "k2");
  const Went sends{"s", 0, 8, 0, 8}, takes{"k", 8, 0, 8, 0};
  GPS_CHECK(WaitedIn(c.plan, {sends, takes, {"s2", 0, 0, 0, 0}}) == 6000);
  const std::vector<Went> kept{
      sends, takes, {"s2", 0, 8, 0, 8}, {"v", 8, 0, 8, 0}};
  GPS_CHECK(WaitedIn(c.plan, kept) == 6000);
  c.plan.elements[3].props["drop"] = "true";
  GPS_CHECK(!WaitedIn(c.plan, kept));
}

}  // namespace

int main() {
  std::puts("-- a source, and what is asked about it");
  const auto asked = [](const std::string& factory,
                        std::map<std::string, std::string> props) {
    Case c;
    c.plan.elements = {El("s", factory, std::move(props)), El("k", "work")};
    c.Link("s", "k");
    c.Pad("s", "src", true, 0);
    c.Pad("k", "sink", false, 0);
    const auto s = c.Ask();
    GPS_CHECK_EQ(s.element, "s");
    const std::string said = "Nothing came from s in 10 s.";
    GPS_CHECK(s.message.starts_with(said));
    return s.message.substr(said.size());
  };
  const std::string camera = " Is the camera on, and is its address right?";
  GPS_CHECK_EQ(asked("rtspsrc", {{"location", "rtsp://10.0.0.7/1"}}), camera);
  GPS_CHECK_EQ(asked("nvurisrcbin", {{"uri", "rtsp://10.0.0.7/1"}}), camera);
  const std::string network =
      " Does the other side send, and are the address and the port right?";
  GPS_CHECK_EQ(asked("udpsrc", {{"port", "5000"}}), network);
  GPS_CHECK_EQ(asked("rtmpsrc", {{"location", "rtmp://10.0.0.7/a"}}), network);
  GPS_CHECK_EQ(asked("v4l2src", {}),
               " Is the device connected, and does no other program use it?");
  GPS_CHECK_EQ(asked("filesrc", {{"location", "/tmp/pipe"}}), "");
  GPS_CHECK_EQ(asked("nvurisrcbin", {{"uri", "file:///tmp/a.mp4"}}), "");

  std::puts(
      "-- several: all named, those of a kind together; one that sends "
      "is not");
  Case c;
  c.plan.elements = {El("m", "mux"),
                     El("door", "rtspsrc", {{"location", "rtsp://a"}}),
                     El("v", "v4l2src"),
                     El("yard", "rtspsrc", {{"location", "rtsp://b"}}),
                     El("gate", "rtspsrc", {{"location", "rtsp://c"}}),
                     El("roof", "rtspsrc", {{"location", "rtsp://d"}})};
  for (const char* s : {"door", "v", "yard", "gate", "roof"}) c.Link(s, "m");
  c.Pad("gate", "recv_rtp_src_0", true, 12);  // the others have no pad yet
  c.Pad("m", "sink_0", false, 12, "video/x-raw");
  c.Pad("m", "src", true, 0);
  Says(c.Ask(1500), "door",
       "Nothing came from door, yard and roof in 1.5 s. Are the cameras on, "
       "and are their addresses right? Nothing came from v in 1.5 s. Is the "
       "device connected, and does no other program use it?");

  std::puts("-- the first with the stream that lets nothing out");
  Case w;
  w.plan.elements = {El("k", "work"), El("b", "work"), El("a", "work"),
                     El("s", "udpsrc")};
  w.Link("s", "a"), w.Link("a", "b"), w.Link("b", "k");
  w.Pad("s", "src", true, 9);
  w.Pad("a", "sink", false, 9, "audio/x-raw, rate=(int)48000");
  w.Pad("a", "src", true, 0);
  w.Pad("b", "sink", false, 0);
  w.Pad("b", "src", true, 0);
  w.Pad("k", "sink", false, 0);
  Says(w.Ask(), "a",
       "a took sound in but let none out in 10 s. Look at its properties.");
  // One of its outputs works.
  w.Pad("a", "src_1", true, 4);
  w.pads[1].caps = "video/mpegts";
  Says(w.Ask(), "a",
       "a took pictures in but let none out at src in 10 s. What came in may "
       "hold nothing for that output.");
  for (PadState& p : w.pads) p.passed = 1;  // nobody to name
  GPS_CHECK(w.Ask(40).element.empty() &&
            gps::testing::Contains(w.Ask(40).message, "in 40 ms"));

  Case over;
  over.plan.elements = {El("s", "udpsrc"), El("k", "work")};
  over.Link("s", "k");
  GPS_CHECK(gps::testing::Contains(
      engine::SilenceOf(over.plan, over.pads, Factories(), 20, true).message,
      "Nothing came from s before its end."));

  std::puts("-- branches that wait for each other");
  Case t;
  t.plan.elements = {El("s", "udpsrc"), El("t", "work"), El("x", "work"),
                     El("y", "work")};
  t.Link("s", "t"), t.Link("t", "x"), t.Link("t", "y");
  t.Pad("s", "src", true, 1);
  t.Pad("t", "sink", false, 1);
  t.Pad("t", "src_0", true, 1);
  t.Pad("t", "src_1", true, 0);
  Says(t.Ask(), "t",
       "A queue is missing: the branches after t wait for each other. Put a "
       "queue at the beginning of each.");

  GPS_CHECK_EQ(t.Ask().queues.size(), 2u);
  // Each branch got something; what comes later in one waits for more.
  t.pads.back().passed = 1;
  t.Pad("x", "sink", false, 1, "video/x-h264"), t.Pad("x", "src", true, 0);
  t.plan.elements.push_back(El("k", "work"));
  t.Link("x", "k");
  GPS_CHECK_EQ(t.Ask().element, "t");
  GPS_CHECK_EQ(t.Ask().queues.size(), 2u);

  std::puts("-- an encoder that looks far ahead, behind a tee");
  Case e;
  e.plan.elements = {El("s", "udpsrc"), El("t", "work"), El("q", "queue"),
                     El("x", "work"),   El("c", "work"), El("enc", "x264enc")};
  e.Link("s", "t"), e.Link("t", "q"), e.Link("q", "x");
  e.Link("t", "c"), e.Link("c", "enc");
  e.Pad("s", "src", true, 9);
  e.Pad("t", "src_0", true, 9), e.Pad("t", "src_1", true, 9);
  e.Pad("q", "src", true, 9), e.Pad("c", "src", true, 9);
  e.Pad("enc", "sink", false, 9, "video/x-raw");
  e.Pad("enc", "src", true, 0);
  Says(e.Ask(), "enc",
       "enc wants dozens of pictures before it gives the first, and the other "
       "branch of t cannot wait for it. Set its tune to zerolatency.");
  e.plan.elements.back().props["tune"] = "zerolatency";
  Says(e.Ask(), "enc",
       "enc took pictures in but let none out in 10 s. Look at its "
       "properties.");

  std::puts("-- an input without a link");
  Case u;
  u.plan.elements = {El("q", "work"), El("k", "work")};
  u.Link("q", "k");
  Says(u.Ask(), "q",
       "Nothing can come into q: its input has no link. Link a source to it.");

  std::puts("-- a part: no element is a source");
  GPS_CHECK(!engine::PartOf(t.plan, t.pads, Factories()));
  Case part;
  part.plan.elements = {El("small", "work"), El("mix", "mux"),
                        El("colour", "work")};
  part.Link("small", "mix"), part.Link("mix", "colour");
  part.Pad("small", "sink", false, 0), part.Pad("small", "src", true, 0);
  part.Pad("mix", "sink_0", false, 0), part.Pad("mix", "src", true, 0);
  part.Pad("colour", "sink", false, 0), part.Pad("colour", "src", true, 0);
  part.pads.front().linked = part.pads.back().linked = false;
  const auto said = [&part] {
    const auto all = engine::PartOf(part.plan, part.pads, Factories());
    return all ? all->element + all->message.substr(0, all->message.find(". "))
               : "";
  };
  GPS_CHECK_EQ(said(),
               "This is a part: small.sink is free for what comes in, "
               "colour.src for what goes out");
  part.plan.elements.push_back(El("other", "mux"));  // no input made yet
  part.pads.pop_back();
  GPS_CHECK_EQ(said(),
               "This is a part: small.sink and other are free for what comes "
               "in");
  part.plan.elements.push_back(El("far", "udpsrc"));
  GPS_CHECK_EQ(said(), "");
  t.plan.elements.erase(t.plan.elements.begin());  // its source
  t.plan.links.erase(t.plan.links.begin());
  const auto forked = engine::PartOf(t.plan, t.pads, Factories());
  GPS_CHECK(forked && forked->element == "t" &&
            forked->message.starts_with("A queue is missing"));

  std::puts("-- a model that is made ready");
  Case model;
  model.plan.elements = {El("s", "udpsrc"), El("infer", "nvinfer"),
                         El("k", "work")};
  model.Link("s", "infer"), model.Link("infer", "k");
  model.Pad("s", "src", true, 9);
  model.Pad("infer", "sink", false, 9, "video/x-raw(memory:NVMM)");
  model.Pad("infer", "src", true, 0);
  GPS_CHECK(gps::testing::Contains(model.Ask().message, "can take minutes"));

  std::puts("-- when a run is asked: what gave nothing for five seconds");
  WhenARunIsAsked();
  return gps::testing::Finish("silence_test");
}
