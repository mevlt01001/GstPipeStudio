// editrules_test.cc – which pad a link goes to, and what an edit takes along.
// SPDX-License-Identifier: MIT
#include "doc/editrules/editrules.h"

#include <cstddef>
#include <cstdio>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "engine/api/tests/fake.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"
#include "testing/check.h"

namespace doc = gps::doc;
namespace model = gps::model;
namespace testing = gps::testing;
using doc::Editor;
using doc::Ends;
using model::Graph;

namespace {

testing::FakeEngine g_engine;

// A document with one element "<factory>" of each, named by its factory.
Graph with(const std::vector<std::string>& factories) {
  Graph g;
  for (const std::string& f : factories) {
    g.add(Graph::Element{f, f, "", {}, {}, {}});
  }
  return g;
}

// Every link as "src.pad>sink.pad", in one line.
std::string links(const Graph& g) {
  std::string out;
  for (const auto& l : g.links()) {
    out += (out.empty() ? "" : " ") + model::DisplayName(l.src) + ">" +
           model::DisplayName(l.sink);
  }
  return out;
}

int asked(const Graph& g, const std::string& element,
          const std::string& tmpl = "src_%u") {
  const auto& r = g.find(element)->request_src;
  return r.count(tmpl) ? r.at(tmpl) : 0;
}

void ok(const doc::Why& why) {
  GPS_CHECK(!why);
  if (why) std::printf("   %s\n", why->c_str());
}

void refused(const doc::Why& why, const std::string& text) {
  GPS_CHECK(why && testing::contains(*why, text));
  if (why && !testing::contains(*why, text)) {
    std::printf("   said: %s\n   want: %s\n", why->c_str(), text.c_str());
  }
}

void pads() {
  std::puts("-- src pads");
  Graph g = with({"videotestsrc", "tee", "k1", "k2", "k3", "decodebin", "demux",
                  "wavparse", "fakesink", "gone", "conf"});
  Editor e(g, g_engine);
  ok(e.connect({"videotestsrc", "", "tee", ""}, "video/x-raw"));
  GPS_CHECK(links(g) == "videotestsrc.src>tee.sink" &&
            g.links()[0].caps == "video/x-raw");
  refused(e.connect({"videotestsrc", "", "k1", ""}, ""),
          "videotestsrc.src is linked already, to tee.sink");

  ok(e.connect({"tee", "", "k1", "sink"}, ""));  // the only template
  ok(e.connect({"tee", "src_%u", "k2", ""}, ""));
  refused(e.connect({"tee", "src_%u#3", "k3", ""}, ""),
          "the next pad tee makes from src_%u is src_%u#2");
  refused(e.connect({"tee", "src_%u#1", "k3", ""}, ""),
          "tee.src_%u#1 is linked already");
  ok(e.connect({"tee", "src_%u#2", "k3", ""}, ""));
  GPS_CHECK_EQ(links(g),
               std::string("videotestsrc.src>tee.sink tee.src_%u#0>k1.sink "
                           "tee.src_%u#1>k2.sink tee.src_%u#2>k3.sink"));
  GPS_CHECK_EQ(asked(g, "tee"), 3);
  refused(e.connect({"tee", "src_0", "fakesink", ""}, ""),
          "tee has no pad src_0; its pads are made from src_%u");
  refused(e.connect({"tee", "zzz", "fakesink", ""}, ""),
          "tee has no src pad zzz; it has src_%u");
  refused(e.connect({"fakesink", "src", "tee", ""}, ""),
          "fakesink has no src pad");
  refused(e.connect({"videotestsrc", "src#0", "fakesink", ""}, ""),
          "src is one pad");
  refused(e.connect({"nobody", "", "fakesink", ""}, ""),
          "there is no element named nobody");
  GPS_CHECK_EQ(asked(g, "tee"), 3);  // a refused link asks for no pad

  g = with({"decodebin", "demux", "wavparse", "multi", "k1", "k2", "k3", "gone",
            "conf"});
  ok(e.connect({"decodebin", "", "k1", ""},
               ""));  // Sometimes: numbered, not asked for, any number
  ok(e.connect({"decodebin", "src_%u#4", "k2", ""}, ""));
  ok(e.connect({"wavparse", "src", "k3", ""}, ""));
  GPS_CHECK_EQ(
      links(g),
      std::string("decodebin.src_%u#0>k1.sink decodebin.src_%u#4>k2.sink "
                  "wavparse.src#0>k3.sink"));
  GPS_CHECK_EQ(asked(g, "decodebin"), 0);
  refused(e.connect({"demux", "", "multi", ""}, ""),
          "demux has several src pads, name one: audio_%u, video_%u");

  std::puts("-- sink pads");
  g = with(
      {"v1", "v2", "v3", "v4", "compositor", "flvmux", "overlay", "fakesink"});
  ok(e.connect({"v1", "", "compositor", ""}, ""));
  ok(e.connect({"v2", "", "compositor", "sink_%u"}, ""));
  refused(e.connect({"v3", "", "compositor", "sink_2"}, ""),
          "its pads are made from sink_%u");
  refused(e.connect({"v3", "", "videotestsrc", ""}, ""),
          "no element named videotestsrc");
  refused(e.connect({"v3", "", "v4", "sink"}, ""), "v4 has no sink pad");
  ok(e.connect({"v3", "", "flvmux", "video"}, ""));
  refused(e.connect({"v4", "", "flvmux", "video"}, ""),
          "flvmux.video is linked already");
  ok(e.connect({"v4", "", "flvmux", ""}, ""));  // the one that is still free
  GPS_CHECK_EQ(
      links(g),
      std::string("v1.src>compositor.sink_%u v2.src>compositor.sink_%u "
                  "v3.src>flvmux.video v4.src>flvmux.audio"));
  refused(e.connect({"compositor", "", "flvmux", ""}, ""),
          "flvmux has no free sink pad");
  refused(e.connect({"compositor", "", "overlay", ""}, ""),
          "overlay has several sink pads, name one: video_sink, text_sink");

  std::puts("-- several pads: the one that fits the other end");
  const auto carries = [](const std::string& factory, size_t pad,
                          const std::string& media,
                          const std::string& feature = "") {
    g_engine.known.at(factory).pad_templates[pad].structures = {
        {media,
         feature.empty() ? std::vector<std::string>{}
                         : std::vector<std::string>{feature},
         {}}};
  };
  g_engine.knows("mux", "audio_%u?|video_%u?|gpu_%u?|<src");
  carries("mux", 0, "audio/x-raw");
  carries("mux", 1, "video/x-h264");
  carries("mux", 2, "video/x-h264", "memory:NVMM");
  g_engine.knows("parse", "sink|<src");
  carries("parse", 1, "video/x-h264");
  g_engine.knows("split", "sink|<audio_%u~|<video_%u~");
  carries("split", 1, "audio/x-raw");
  carries("split", 2, "video/x-raw");
  g_engine.knows("view", "sink");
  carries("view", 0, "video/x-raw");
  g_engine.knows("any", "<src");
  g = with({"parse", "mux", "split", "view", "any", "odd"});
  g_engine.knows("odd", "<src");
  carries("odd", 0, "text/x-raw");
  ok(e.connect({"parse", "", "mux", ""}, ""));
  ok(e.connect({"split", "", "view", ""}, ""));
  GPS_CHECK_EQ(
      links(g),
      std::string("parse.src>mux.video_%u split.video_%u#0>view.sink"));
  refused(
      e.connect({"any", "", "mux", ""}, ""),
      "mux has several sink pads, name one: audio_%u, video_%u, gpu_%u");  // it
                                                                           // may
                                                                           // carry
                                                                           // anything
  refused(e.connect({"odd", "", "mux", ""}, ""),
          "mux has several sink pads, name one: audio_%u, video_%u, gpu_%u");

  std::puts("-- pads nobody knows; references");
  g = with({"gone", "conf", "v1", "v2"});
  g.add(Graph::Template{"cam#1", {{"template", "cam"}}});
  ok(e.connect({"gone", "out_0", "conf", "in_sink"},
               ""));  // not installed; no pad templates
  refused(e.connect({"conf", "", "gone", "x"}, ""), "name the pad of conf");
  refused(e.connect({"gone", "out_0", "conf", "other"}, ""),
          "gone.out_0 is linked already");
  ok(e.connect({"v1", "", "cam#1", "q.sink"}, ""));
  refused(e.connect({"cam#1", "t.src_%u#0", "v2", ""}, ""),
          "v2 has no sink pad");
  refused(
      e.connect({"cam#1", "src", "conf", "a"}, ""),
      "cam#1 is a template reference: name its pad as <element inside>.<pad>");
  GPS_CHECK_EQ(links(g),
               std::string("gone.out_0>conf.in_sink v1.src>cam#1.q.sink"));
}

void loops() {
  std::puts("-- loops");
  Graph g = with({"queue", "identity"});
  g.add(Graph::Template{"cam#1", {{"template", "cam"}}});
  Editor e(g, g_engine);
  refused(e.connect({"queue", "", "queue", ""}, ""), "back into itself");
  ok(e.connect({"queue", "", "identity", ""}, ""));
  refused(e.connect({"identity", "", "queue", ""}, ""),
          "Ouroboros!: Linking 'identity' into 'queue'");
  ok(e.connect({"identity", "", "cam#1", "a.sink"},
               ""));  // what is inside it is not known
  ok(e.connect({"cam#1", "b.src", "queue", ""}, ""));
}

void unlinking() {
  std::puts("-- taking links away: the later Request pads move down");
  Graph g = with({"tee", "k1", "k2", "k3", "decodebin"});
  Editor e(g, g_engine);
  for (const char* k : {"k1", "k2", "k3"}) {
    ok(e.connect({"tee", "", k, ""}, ""));
  }
  refused(e.disconnect("tee", ""),
          "tee has several linked src pads, name one: src_%u#0, src_%u#1, "
          "src_%u#2");
  refused(e.disconnect("tee", "src_%u"), "several");
  ok(e.SetCaps("tee", "src_%u#2", "video/x-raw"));
  ok(e.disconnect("tee", "src_%u#0"));
  GPS_CHECK_EQ(links(g),
               std::string("tee.src_%u#0>k2.sink tee.src_%u#1>k3.sink"));
  GPS_CHECK(asked(g, "tee") == 2 && g.links()[1].caps == "video/x-raw");
  ok(e.remove("k2", true));
  GPS_CHECK_EQ(links(g), std::string("tee.src_%u#0>k3.sink"));
  ok(e.disconnect("tee", "src_%u"));  // the template, with one link
  GPS_CHECK(links(g).empty() && g.find("tee")->request_src.empty());
  refused(e.disconnect("tee", ""), "tee has no linked src pad");
  refused(e.SetCaps("none", "", "x"), "no element named none");

  ok(e.connect({"decodebin", "", "k1", ""},
               ""));  // Sometimes pads are numbered as they come: no moving
  ok(e.connect({"decodebin", "", "k3", ""}, ""));
  ok(e.disconnect("decodebin", "src_%u#0"));
  GPS_CHECK_EQ(links(g), std::string("decodebin.src_%u#1>k3.sink"));

  std::puts(
      "-- every link into a removed element goes, also two from the same one");
  g = with({"v1", "v2", "compositor", "k1"});
  ok(e.connect({"v1", "", "compositor", ""}, "", {{"xpos", "3"}}));
  refused(e.connect({"v2", "", "compositor", ""}, "", {{"left", "3"}}),
          "the pad compositor.sink_%u has no property left");
  ok(e.connect({"v2", "", "compositor", ""}, ""));
  ok(e.SetSinkPadProperties("v2", "", {{"xpos", "9"}, {"ypos", std::nullopt}}));
  refused(e.SetSinkPadProperties("v2", "src", {{"xpos", "1"}, {"left", "1"}}),
          "has no property left");
  refused(e.SetSinkPadProperties("k1", "", {}), "has no linked src pad");
  GPS_CHECK(g.links()[0].sink_pad_props.at("xpos") == "3" &&
            g.links()[1].sink_pad_props.at("xpos") == "9");
  ok(e.SetSinkPadProperties("v1", "", {{"xpos", std::nullopt}}));
  GPS_CHECK(g.links()[0].sink_pad_props.empty() &&
            g.links()[1].sink_pad_props.size() == 1);

  g = with({"tee", "compositor", "k1"});
  ok(e.connect({"tee", "", "compositor", ""}, ""));
  ok(e.connect({"tee", "", "k1", ""}, ""));
  ok(e.connect({"tee", "", "compositor", ""}, ""));
  ok(e.remove("compositor", false));
  GPS_CHECK(links(g) == "tee.src_%u#0>k1.sink" && asked(g, "tee") == 1);
}

void removing() {
  std::puts("-- remove");
  Graph g = with({"tee", "queue", "compositor", "identity", "k1"});
  Editor e(g, g_engine);
  ok(e.connect({"tee", "", "queue", ""}, ""));
  ok(e.connect({"queue", "", "compositor", ""}, "video/x-raw"));
  g.links()[1].sink_pad_props = {{"xpos", "5"}};
  ok(e.expose("level", "queue", "max-size-buffers"));
  ok(e.expose("sync", "k1", "sync"));
  ok(e.remove("queue", true));
  GPS_CHECK_EQ(links(g), std::string("tee.src_%u#0>compositor.sink_%u"));
  GPS_CHECK(g.links()[0].caps == "video/x-raw" &&
            g.links()[0].sink_pad_props.at("xpos") == "5" &&
            asked(g, "tee") == 1);
  GPS_CHECK(!g.find("queue") && g.exposed().size() == 1 &&
            g.exposed()[0].name == "sync");
  refused(e.remove("queue", true), "no element named queue");

  std::puts(
      "-- remove: the last member of a template copy takes the copy along");
  g = with({"a", "b", "c"});
  g.elements()[0].group = g.elements()[1].group = "in#1";
  g.add(Graph::Template{"in#1",
                        {{"template", "in"},
                         {"parent", "out#1"},
                         {"local.a", "x"},
                         {"local.b", "y"},
                         {"param.p", "a.sync"},
                         {"param.q", "b.sync"}}});
  g.add(
      Graph::Template{"out#1", {{"template", "out"}, {"local.in#1", "in#1"}}});
  g.add(Graph::Template{"cam#1", {{"template", "cam"}}});
  ok(e.remove("a", false));
  GPS_CHECK(g.templates().size() == 3 && !g.templates()[0].get("local.a") &&
            !g.templates()[0].get("param.p"));
  GPS_CHECK(g.templates()[0].get("local.b") && g.templates()[0].get("param.q"));
  ok(e.remove("b", false));
  GPS_CHECK(g.templates().size() == 1 && g.templates()[0].id == "cam#1");
  ok(e.connect({"c", "", "cam#1", "q.sink"}, ""));
  ok(e.connect({"cam#1", "q.src", "c", ""}, ""));
  ok(e.expose("w", "cam#1", "q.caps.width"));
  ok(e.remove("cam#1", false));  // a reference
  GPS_CHECK(g.templates().empty() && g.links().empty() && g.exposed().empty());
}

void values() {
  std::puts("-- elements and properties");
  Graph g;
  g.SetHeader({"p", false, 4, 0});
  Editor e(g, g_engine);
  auto added = e.add("videotestsrc", {{"pattern", "ball"}});
  GPS_CHECK(std::holds_alternative<Editor::Added>(added) &&
            std::get<Editor::Added>(added).names[0] == "videotestsrc_4");
  GPS_CHECK(g.header().next == 5 &&
            g.find("videotestsrc_4")->props.at("pattern") == "ball");
  GPS_CHECK(testing::contains(std::get<std::string>(e.add("nope", {})),
                              "nope was not found"));
  GPS_CHECK(testing::contains(
      std::get<std::string>(e.add("videotestsrc", {{"colour", "1"}})),
      "(videotestsrc) has no property colour"));
  GPS_CHECK(g.elements().size() == 1 && g.header().next == 5);

  const std::string v = "videotestsrc_4";
  ok(e.SetProperties(v, {{"num-buffers", "3"}, {"pattern", std::nullopt}}));
  GPS_CHECK(g.find(v)->props == (doc::Values{{"num-buffers", "3"}}));
  refused(e.SetProperties(v, {{"num-buffers", "9"}, {"stats", "1"}}),
          v + ".stats cannot be written");
  refused(e.SetProperties(v, {{"colour", std::nullopt}}),
          "has no property colour");
  GPS_CHECK(g.find(v)->props.at("num-buffers") == "3");
  g.find(v)->props["old"] =
      "1";  // what the registry does not know any more can go
  ok(e.SetProperties(v, {{"old", std::nullopt}}));
  g.add(Graph::Element{"g", "gone", "", {}, {}, {}});
  ok(e.SetProperties(
      "g", {{"anything", "1"}}));  // not installed: validation will say

  std::puts("-- parameters");
  ok(e.expose("frames", v, "num-buffers"));
  ok(e.expose("frames", v, "pattern"));
  GPS_CHECK(g.exposed().size() == 1 && g.exposed()[0].property == "pattern");
  refused(e.expose("x", v, "colour"), "has no property colour");
  refused(e.expose("x", "nobody", "colour"), "no element named nobody");
  for (const char* bad : {"", "a=b", "a\nb"}) {
    refused(e.expose(bad, v, "pattern"), "cannot be a parameter's name");
  }

  std::puts("-- append: new names, the same links");
  Graph other = with({"videotestsrc", "tee", "compositor"});
  other.find("tee")->request_src["src_%u"] = 1;
  other.add(Graph::Link{
      {"videotestsrc", "src", -1}, {"tee", "sink"}, "video/x-raw", {}});
  other.add(Graph::Link{
      {"tee", "src_%u", 0}, {"compositor", "sink_%u"}, "", {{"xpos", "7"}}});
  const auto names = e.append(other).names;
  GPS_CHECK(names == (std::vector<std::string>{"videotestsrc_5", "tee_6",
                                               "compositor_7"}) &&
            g.header().next == 8);
  GPS_CHECK_EQ(
      links(g),
      std::string(
          "videotestsrc_5.src>tee_6.sink tee_6.src_%u#0>compositor_7.sink_%u"));
  GPS_CHECK(g.links()[0].caps == "video/x-raw" &&
            g.links()[1].sink_pad_props.at("xpos") == "7" &&
            asked(g, "tee_6") == 1);
}

void references() {
  std::puts("-- references to templates that are there");
  Graph cam = with({"v1", "tee", "queue", "identity", "wavparse", "decodebin",
                    "compositor", "gone"});
  cam.add(Graph::Link{{"v1", "src", -1}, {"tee", "sink"}, "", {}});
  cam.add(
      Graph::Link{{"decodebin", "src_%u", 0}, {"identity", "sink"}, "", {}});
  cam.add(Graph::Expose{"wide", "queue", "max-size-buffers"});
  std::string open;
  for (const auto& p : doc::OpenPads(cam, g_engine)) {
    open +=
        (open.empty() ? "" : " ") + std::string(p.is_src ? "<" : "") + p.name;
  }
  GPS_CHECK_EQ(
      open,
      std::string(
          "queue.sink <queue.src <identity.src wavparse.sink <wavparse.src "
          "decodebin.sink compositor.sink_%u <compositor.src"));

  Graph one = with({"queue"}), several = cam,
        g = with({"v1", "v2", "k1", "k2"});
  Editor e(g, g_engine,
           [&](const std::string& name) -> std::variant<Graph, std::string> {
             if (name == "one") return one;
             if (name == "several cams") return several;
             return "not found";
           });
  auto add = [&](const std::string& name, const doc::Values& parameters = {}) {
    const auto a = e.AddTemplate(name, parameters);
    return std::holds_alternative<std::string>(a)
               ? std::get<std::string>(a)
               : std::get<Editor::Added>(a).names.at(0);
  };
  GPS_CHECK_EQ(add("several cams", {{"wide", "3"}}),
               std::string("several_cams_0"));
  GPS_CHECK_EQ(add("one"), std::string("one_1"));
  GPS_CHECK(g.header().next == 2 &&
            g.templates()[0].keys ==
                (std::vector<std::pair<std::string, std::string>>{
                    {"template", "several cams"}, {"prop.wide", "3"}}));
  GPS_CHECK_EQ(add("none"), std::string("template none: not found"));
  GPS_CHECK_EQ(
      add("several cams", {{"high", "3"}}),
      std::string("template several cams has no parameter high; it has wide"));
  GPS_CHECK_EQ(add("one", {{"high", "3"}}),
               std::string("template one has no parameter high; it has none"));
  GPS_CHECK_EQ(add("a\nb"), std::string("'a\nb' cannot be a template's name"));
  GPS_CHECK_EQ(g.templates().size(), size_t(2));

  ok(e.connect({"v1", "", "one_1", ""}, ""));  // its one open pad
  ok(e.connect({"one_1", "", "several_cams_0", "queue.sink"}, ""));
  refused(e.connect({"one_1", "", "k1", ""}, ""),
          "one_1.queue.src is linked already");
  refused(e.connect({"v2", "", "several_cams_0", "queue.sink"}, ""),
          "several_cams_0.queue.sink is linked already");
  refused(e.connect({"several_cams_0", "src", "k1", ""}, ""),
          "several_cams_0 has no src pad src; it has queue.src, identity.src, "
          "wavparse.src, compositor.src");
  refused(e.connect({"several_cams_0", "tee.src_%u", "k1", ""}, ""),
          "has no src pad tee.src_%u");  // it would have to ask for it
  refused(e.connect({"several_cams_0", "", "k1", ""}, ""),
          "has several src pads, name one: queue.src, identity.src, "
          "compositor.src");
  ok(e.connect({"several_cams_0", "wavparse.src", "k1", ""}, ""));
  ok(e.connect({"v2", "", "several_cams_0", "compositor.sink_%u"}, ""));
  GPS_CHECK_EQ(
      links(g),
      std::string(
          "v1.src>one_1.queue.sink one_1.queue.src>several_cams_0.queue.sink "
          "several_cams_0.wavparse.src#0>k1.sink "
          "v2.src>several_cams_0.compositor.sink_%u"));

  ok(e.SetProperties("several_cams_0", {{"wide", "5"}}));
  GPS_CHECK(*g.templates()[0].get("prop.wide") == "5" &&
            g.templates()[0].keys.size() == 2);
  refused(e.SetProperties("several_cams_0", {{"wide", "6"}, {"high", "1"}}),
          "has no parameter high");
  GPS_CHECK(*g.templates()[0].get("prop.wide") == "5");
  ok(e.SetProperties("several_cams_0", {{"wide", std::nullopt}}));
  GPS_CHECK(!g.templates()[0].get("prop.wide"));
  ok(e.expose("w", "several_cams_0",
              "wide"));  // its parameter becomes the document's
  ok(e.expose("s", "several_cams_0", "identity.sync"));
  GPS_CHECK(g.exposed()[0].property == "queue.max-size-buffers" &&
            g.exposed()[1].property == "identity.sync");
  refused(e.expose("x", "several_cams_0", "sync"),
          "name its property as <element inside>.<property>");
}

}  // namespace

int main() {
  g_engine.knows("videotestsrc", "<src", {"pattern", "num-buffers", "-stats"});
  for (const char* v : {"v1", "v2", "v3", "v4"}) g_engine.knows(v, "<src");
  for (const char* k : {"k1", "k2", "k3", "fakesink"}) {
    g_engine.knows(k, "sink", {"sync"});
  }
  for (const char* q : {"queue", "identity", "a", "b", "c"}) {
    g_engine.knows(q, "sink|<src", {"max-size-buffers", "sync"});
  }
  g_engine.knows("tee", "sink|<src_%u?");
  g_engine.knows("decodebin", "sink|<src_%u~");
  g_engine.knows("wavparse", "sink|<src~");
  g_engine.knows("demux", "sink|<audio_%u~|<video_%u~");
  g_engine.knows("multi", "sink");
  g_engine.knows("compositor", "sink_%u?|<src");
  for (const char* p : {"xpos", "ypos"}) {
    g_engine.known["compositor"]
        .pad_templates[0]
        .pad_properties.emplace_back()
        .name = p;
  }
  for (auto& p : g_engine.known["compositor"].pad_templates[0].pad_properties) {
    p.writable = true;
  }
  g_engine.knows("flvmux", "audio?|video?|<src");
  g_engine.knows("overlay", "video_sink|text_sink|<src");
  g_engine.knows("conf", "");  // a gstgpsconf element
  pads();
  loops();
  unlinking();
  removing();
  references();
  values();
  return testing::finish("editrules_test");
}
