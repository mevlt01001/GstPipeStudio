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
Graph With(const std::vector<std::string>& factories) {
  Graph g;
  for (const std::string& f : factories) {
    g.Add(Graph::Element{f, f, "", {}, {}, {}});
  }
  return g;
}

// Every link as "src.pad>sink.pad", in one line.
std::string Links(const Graph& g) {
  std::string out;
  for (const auto& l : g.links()) {
    out += (out.empty() ? "" : " ") + model::DisplayName(l.src) + ">" +
           model::DisplayName(l.sink);
  }
  return out;
}

int Asked(const Graph& g, const std::string& element,
          const std::string& tmpl = "src_%u") {
  const auto& r = g.Find(element)->request_src;
  return r.count(tmpl) ? r.at(tmpl) : 0;
}

void Ok(const doc::Why& why) {
  GPS_CHECK(!why);
  if (why) std::printf("   %s\n", why->c_str());
}

void Refused(const doc::Why& why, const std::string& text) {
  GPS_CHECK(why && testing::Contains(*why, text));
  if (why && !testing::Contains(*why, text)) {
    std::printf("   said: %s\n   want: %s\n", why->c_str(), text.c_str());
  }
}

void pads() {
  std::puts("-- src pads");
  Graph g = With({"videotestsrc", "tee", "k1", "k2", "k3", "decodebin", "demux",
                  "wavparse", "fakesink", "gone", "conf"});
  Editor e(g, g_engine);
  Ok(e.Connect({"videotestsrc", "", "tee", ""}, "video/x-raw"));
  GPS_CHECK(Links(g) == "videotestsrc.src>tee.sink" &&
            g.links()[0].caps == "video/x-raw");
  Refused(e.Connect({"videotestsrc", "", "k1", ""}, ""),
          "videotestsrc.src is linked already, to tee.sink");

  Ok(e.Connect({"tee", "", "k1", "sink"}, ""));  // the only template
  Ok(e.Connect({"tee", "src_%u", "k2", ""}, ""));
  Refused(e.Connect({"tee", "src_%u#3", "k3", ""}, ""),
          "the next pad tee makes from src_%u is src_%u#2");
  Refused(e.Connect({"tee", "src_%u#1", "k3", ""}, ""),
          "tee.src_%u#1 is linked already");
  Ok(e.Connect({"tee", "src_%u#2", "k3", ""}, ""));
  GPS_CHECK_EQ(Links(g),
               std::string("videotestsrc.src>tee.sink tee.src_%u#0>k1.sink "
                           "tee.src_%u#1>k2.sink tee.src_%u#2>k3.sink"));
  GPS_CHECK_EQ(Asked(g, "tee"), 3);
  Refused(e.Connect({"tee", "src_0", "fakesink", ""}, ""),
          "tee has no pad src_0; its pads are made from src_%u");
  Refused(e.Connect({"tee", "zzz", "fakesink", ""}, ""),
          "tee has no src pad zzz; it has src_%u");
  Refused(e.Connect({"fakesink", "src", "tee", ""}, ""),
          "fakesink has no src pad");
  Refused(e.Connect({"videotestsrc", "src#0", "fakesink", ""}, ""),
          "src is one pad");
  Refused(e.Connect({"nobody", "", "fakesink", ""}, ""),
          "there is no element named nobody. These are there: ");
  GPS_CHECK_EQ(Asked(g, "tee"), 3);  // a refused link asks for no pad

  g = With({"decodebin", "demux", "wavparse", "multi", "k1", "k2", "k3", "gone",
            "conf"});
  Ok(e.Connect({"decodebin", "", "k1", ""},
               ""));  // Sometimes: numbered, not asked for, any number
  Ok(e.Connect({"decodebin", "src_%u#4", "k2", ""}, ""));
  Ok(e.Connect({"wavparse", "src", "k3", ""}, ""));
  GPS_CHECK_EQ(
      Links(g),
      std::string("decodebin.src_%u#0>k1.sink decodebin.src_%u#4>k2.sink "
                  "wavparse.src#0>k3.sink"));
  GPS_CHECK_EQ(Asked(g, "decodebin"), 0);
  Refused(e.Connect({"demux", "", "multi", ""}, ""),
          "demux has several src pads, name one: audio_%u, video_%u");

  std::puts("-- sink pads");
  g = With(
      {"v1", "v2", "v3", "v4", "compositor", "flvmux", "overlay", "fakesink"});
  Ok(e.Connect({"v1", "", "compositor", ""}, ""));
  Ok(e.Connect({"v2", "", "compositor", "sink_%u"}, ""));
  Refused(e.Connect({"v3", "", "compositor", "sink_2"}, ""),
          "its pads are made from sink_%u");
  Refused(e.Connect({"v3", "", "videotestsrc", ""}, ""),
          "no element named videotestsrc");
  Refused(e.Connect({"v3", "", "v4", "sink"}, ""), "v4 has no sink pad");
  Ok(e.Connect({"v3", "", "flvmux", "video"}, ""));
  Refused(e.Connect({"v4", "", "flvmux", "video"}, ""),
          "flvmux.video is linked already");
  Ok(e.Connect({"v4", "", "flvmux", ""}, ""));  // the one that is still free
  GPS_CHECK_EQ(
      Links(g),
      std::string("v1.src>compositor.sink_%u v2.src>compositor.sink_%u "
                  "v3.src>flvmux.video v4.src>flvmux.audio"));
  Refused(e.Connect({"compositor", "", "flvmux", ""}, ""),
          "flvmux has no free sink pad");
  Refused(e.Connect({"compositor", "", "overlay", ""}, ""),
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
  g_engine.Knows("mux", "audio_%u?|video_%u?|gpu_%u?|<src");
  carries("mux", 0, "audio/x-raw");
  carries("mux", 1, "video/x-h264");
  carries("mux", 2, "video/x-h264", "memory:NVMM");
  g_engine.Knows("parse", "sink|<src");
  carries("parse", 1, "video/x-h264");
  g_engine.Knows("split", "sink|<audio_%u~|<video_%u~");
  carries("split", 1, "audio/x-raw");
  carries("split", 2, "video/x-raw");
  g_engine.Knows("view", "sink");
  carries("view", 0, "video/x-raw");
  g_engine.Knows("any", "<src");
  g = With({"parse", "mux", "split", "view", "any", "odd"});
  g_engine.Knows("odd", "<src");
  carries("odd", 0, "text/x-raw");
  Ok(e.Connect({"parse", "", "mux", ""}, ""));
  Ok(e.Connect({"split", "", "view", ""}, ""));
  GPS_CHECK_EQ(
      Links(g),
      std::string("parse.src>mux.video_%u split.video_%u#0>view.sink"));
  Refused(
      e.Connect({"any", "", "mux", ""}, ""),
      "mux has several sink pads, name one: audio_%u, video_%u, gpu_%u");  // it
                                                                           // may
                                                                           // carry
                                                                           // anything
  Refused(e.Connect({"odd", "", "mux", ""}, ""),
          "mux has several sink pads, name one: audio_%u, video_%u, gpu_%u");

  std::puts("-- pads nobody knows; references");
  g = With({"gone", "conf", "v1", "v2"});
  g.Add(Graph::Template{"cam#1", {{"template", "cam"}}});
  Ok(e.Connect({"gone", "out_0", "conf", "in_sink"},
               ""));  // not installed; no pad templates
  Refused(e.Connect({"conf", "", "gone", "x"}, ""), "name the pad of conf");
  Refused(e.Connect({"gone", "out_0", "conf", "other"}, ""),
          "gone.out_0 is linked already");
  Ok(e.Connect({"v1", "", "cam#1", "q.sink"}, ""));
  Refused(e.Connect({"cam#1", "t.src_%u#0", "v2", ""}, ""),
          "v2 has no sink pad");
  Refused(
      e.Connect({"cam#1", "src", "conf", "a"}, ""),
      "cam#1 is a template reference: name its pad as <element inside>.<pad>");
  GPS_CHECK_EQ(Links(g),
               std::string("gone.out_0>conf.in_sink v1.src>cam#1.q.sink"));
}

void Loops() {
  std::puts("-- loops");
  Graph g = With({"queue", "identity"});
  g.Add(Graph::Template{"cam#1", {{"template", "cam"}}});
  Editor e(g, g_engine);
  Refused(e.Connect({"queue", "", "queue", ""}, ""), "back into itself");
  Ok(e.Connect({"queue", "", "identity", ""}, ""));
  Refused(e.Connect({"identity", "", "queue", ""}, ""),
          "Ouroboros!: Linking 'identity' into 'queue'");
  Ok(e.Connect({"identity", "", "cam#1", "a.sink"},
               ""));  // what is inside it is not known
  Ok(e.Connect({"cam#1", "b.src", "queue", ""}, ""));
}

void Unlinking() {
  std::puts("-- taking links away: the later Request pads move down");
  Graph g = With({"tee", "k1", "k2", "k3", "decodebin"});
  Editor e(g, g_engine);
  for (const char* k : {"k1", "k2", "k3"}) {
    Ok(e.Connect({"tee", "", k, ""}, ""));
  }
  Refused(e.Disconnect("tee", ""),
          "tee has several linked src pads, name one: src_%u#0, src_%u#1, "
          "src_%u#2");
  Refused(e.Disconnect("tee", "src_%u"), "several");
  Ok(e.SetCaps("tee", "src_%u#2", "video/x-raw"));
  Ok(e.Disconnect("tee", "src_%u#0"));
  GPS_CHECK_EQ(Links(g),
               std::string("tee.src_%u#0>k2.sink tee.src_%u#1>k3.sink"));
  GPS_CHECK(Asked(g, "tee") == 2 && g.links()[1].caps == "video/x-raw");
  Ok(e.Remove("k2", true));
  GPS_CHECK_EQ(Links(g), std::string("tee.src_%u#0>k3.sink"));
  Ok(e.Disconnect("tee", "src_%u"));  // the template, with one link
  GPS_CHECK(Links(g).empty() && g.Find("tee")->request_src.empty());
  Refused(e.Disconnect("tee", ""), "tee has no linked src pad");
  Refused(e.SetCaps("none", "", "x"), "no element named none");

  Ok(e.Connect({"decodebin", "", "k1", ""},
               ""));  // Sometimes pads are numbered as they come: no moving
  Ok(e.Connect({"decodebin", "", "k3", ""}, ""));
  Ok(e.Disconnect("decodebin", "src_%u#0"));
  GPS_CHECK_EQ(Links(g), std::string("decodebin.src_%u#1>k3.sink"));

  std::puts(
      "-- every link into a removed element goes, also two from the same one");
  g = With({"v1", "v2", "compositor", "k1"});
  Ok(e.Connect({"v1", "", "compositor", ""}, "", {{"xpos", "3"}}));
  Refused(e.Connect({"v2", "", "compositor", ""}, "", {{"left", "3"}}),
          "the pad compositor.sink_%u has no property left");
  Ok(e.Connect({"v2", "", "compositor", ""}, ""));
  Ok(e.SetSinkPadProperties("v2", "", {{"xpos", "9"}, {"ypos", std::nullopt}}));
  Refused(e.SetSinkPadProperties("v2", "src", {{"xpos", "1"}, {"left", "1"}}),
          "has no property left");
  Refused(e.SetSinkPadProperties("k1", "", {}), "has no linked src pad");
  GPS_CHECK(g.links()[0].sink_pad_props.at("xpos") == "3" &&
            g.links()[1].sink_pad_props.at("xpos") == "9");
  Ok(e.SetSinkPadProperties("v1", "", {{"xpos", std::nullopt}}));
  GPS_CHECK(g.links()[0].sink_pad_props.empty() &&
            g.links()[1].sink_pad_props.size() == 1);

  g = With({"tee", "compositor", "k1"});
  Ok(e.Connect({"tee", "", "compositor", ""}, ""));
  Ok(e.Connect({"tee", "", "k1", ""}, ""));
  Ok(e.Connect({"tee", "", "compositor", ""}, ""));
  Ok(e.Remove("compositor", false));
  GPS_CHECK(Links(g) == "tee.src_%u#0>k1.sink" && Asked(g, "tee") == 1);
}

void Twice() {
  std::puts("-- another one like it: its properties, not its links");
  Graph g = With({"v1", "queue"});
  Editor e(g, g_engine);
  Ok(e.Connect({"v1", "", "queue", ""}, ""));
  Ok(e.SetProperties("queue", {{"sync", "true"}}));
  const auto added = e.Duplicate({"queue"});
  const auto* names = std::get_if<Editor::Added>(&added);
  GPS_CHECK(names && names->names.size() == 1);
  if (names) {
    const Graph::Element* twin = g.Find(names->names[0]);
    GPS_CHECK(twin && twin->factory == "queue" &&
              twin->props.at("sync") == "true");
  }
  GPS_CHECK_EQ(g.links().size(), 1U);
  GPS_CHECK(
      std::holds_alternative<std::string>(e.Duplicate({"queue", "nobody"})));
}

void Parts() {
  std::puts("-- a part: the boxes and the links between them");
  Graph g = With({"v1", "tee", "queue", "k1"});
  Editor e(g, g_engine);
  Ok(e.Connect({"v1", "", "tee", ""}, "video/x-raw"));
  Ok(e.Connect({"tee", "", "k1", ""}, ""));
  Ok(e.Connect({"tee", "", "queue", ""}, ""));
  const Graph part = doc::PartOf(g, {"tee", "queue"});
  GPS_CHECK(part.elements().size() == 2 && part.Find("tee"));
  GPS_CHECK_EQ(Links(part), std::string("tee.src_%u#0>queue.sink"));
  GPS_CHECK_EQ(Asked(part, "tee"), 1);  // k1's pad is gone
  GPS_CHECK_EQ(g.links().size(), 3U);   // the document is as it was

  std::puts("-- several duplicated: with what links them, not to the rest");
  const auto added = e.Duplicate({"tee", "queue"});
  const auto* names = std::get_if<Editor::Added>(&added);
  GPS_CHECK(names && names->names.size() == 2 && g.elements().size() == 6 &&
            g.links().size() == 4);
  GPS_CHECK(doc::PartOf(g, {}).elements().empty());
}

void Behind() {
  std::puts("-- a new one behind a pad: linked, or in between");
  Graph g = With({"v1", "v2", "compositor"});
  Editor e(g, g_engine);
  const auto behind = [&](const char* factory, const char* element,
                          const char* pad) {
    const auto added = e.AddAfter(factory, {}, element, pad);
    const auto* why = std::get_if<std::string>(&added);
    return why ? doc::Why(*why) : std::nullopt;
  };
  Ok(behind("queue", "v1", "src"));
  GPS_CHECK_EQ(Links(g), std::string("v1.src>queue_0.sink"));
  Ok(e.Connect({"queue_0", "", "compositor", ""}, "video/x-raw",
               {{"xpos", "3"}}));
  Ok(e.Connect({"v2", "", "compositor", ""}, ""));
  Ok(behind("identity", "queue_0", "src"));  // the first picture stays first
  GPS_CHECK_EQ(Links(g), std::string("v1.src>queue_0.sink "
                                     "identity_1.src>compositor.sink_%u "
                                     "v2.src>compositor.sink_%u "
                                     "queue_0.src>identity_1.sink"));
  GPS_CHECK(g.links()[1].caps.empty() && g.links()[3].caps == "video/x-raw");
  GPS_CHECK(g.links()[3].sink_pad_props.empty() &&
            g.links()[1].sink_pad_props.at("xpos") == "3");
  GPS_CHECK(std::holds_alternative<Editor::Added>(  // the caps asked for it
      e.AddAfter("identity", {}, "queue_0", "src", true)));
  GPS_CHECK(g.links()[3].caps == "video/x-raw" &&
            g.links()[3].src.element == "identity_2" &&
            g.links()[4].caps.empty());
  Ok(behind("tee", "v2", ""));  // no pad named: its only link
  GPS_CHECK_EQ(Asked(g, "tee_3"), 1);
  Refused(behind("fakesink", "v1", "src"), "fakesink_4 has no src pad");
  Refused(behind("videotestsrc", "compositor", ""), "has no sink pad");
  Refused(behind("nosuch", "v1", ""), "nosuch");
  Refused(behind("queue", "none", ""), "no element named none");
}

void Removing() {
  std::puts("-- remove");
  Graph g = With({"tee", "queue", "compositor", "identity", "k1"});
  Editor e(g, g_engine);
  Ok(e.Connect({"tee", "", "queue", ""}, ""));
  Ok(e.Connect({"queue", "", "compositor", ""}, "video/x-raw"));
  g.links()[1].sink_pad_props = {{"xpos", "5"}};
  Ok(e.Expose("level", "queue", "max-size-buffers"));
  Ok(e.Expose("sync", "k1", "sync"));
  Ok(e.Expose("other", "k1", "sync"));
  Ok(e.Unexpose("other"));
  Refused(e.Unexpose("other"), "no parameter named other");
  Ok(e.Remove("queue", true));
  GPS_CHECK_EQ(Links(g), std::string("tee.src_%u#0>compositor.sink_%u"));
  GPS_CHECK(g.links()[0].caps == "video/x-raw" &&
            g.links()[0].sink_pad_props.at("xpos") == "5" &&
            Asked(g, "tee") == 1);
  GPS_CHECK(!g.Find("queue") && g.exposed().size() == 1 &&
            g.exposed()[0].name == "sync");
  Refused(e.Remove("queue", true), "no element named queue");

  std::puts(
      "-- remove: the last member of a template copy takes the copy along");
  g = With({"a", "b", "c"});
  g.elements()[0].group = g.elements()[1].group = "in#1";
  g.Add(Graph::Template{"in#1",
                        {{"template", "in"},
                         {"parent", "out#1"},
                         {"local.a", "x"},
                         {"local.b", "y"},
                         {"param.p", "a.sync"},
                         {"param.q", "b.sync"}}});
  g.Add(
      Graph::Template{"out#1", {{"template", "out"}, {"local.in#1", "in#1"}}});
  g.Add(Graph::Template{"cam#1", {{"template", "cam"}}});
  Ok(e.Remove("a", false));
  GPS_CHECK(g.templates().size() == 3 && !g.templates()[0].Get("local.a") &&
            !g.templates()[0].Get("param.p"));
  GPS_CHECK(g.templates()[0].Get("local.b") && g.templates()[0].Get("param.q"));
  Ok(e.Remove("b", false));
  GPS_CHECK(g.templates().size() == 1 && g.templates()[0].id == "cam#1");
  Ok(e.Connect({"c", "", "cam#1", "q.sink"}, ""));
  Ok(e.Connect({"cam#1", "q.src", "c", ""}, ""));
  Ok(e.Expose("w", "cam#1", "q.caps.width"));
  Ok(e.Remove("cam#1", false));  // a reference
  GPS_CHECK(g.templates().empty() && g.links().empty() && g.exposed().empty());
}

void Values() {
  std::puts("-- elements and properties");
  Graph g;
  g.SetHeader({"p", false, 4, 0});
  Editor e(g, g_engine);
  auto added = e.Add("videotestsrc", {{"pattern", "ball"}});
  GPS_CHECK(std::holds_alternative<Editor::Added>(added) &&
            std::get<Editor::Added>(added).names[0] == "videotestsrc_4");
  GPS_CHECK(g.header().next == 5 &&
            g.Find("videotestsrc_4")->props.at("pattern") == "ball");
  GPS_CHECK(testing::Contains(std::get<std::string>(e.Add("nope", {})),
                              "nope was not found"));
  GPS_CHECK(testing::Contains(
      std::get<std::string>(e.Add("videotestsrc", {{"colour", "1"}})),
      "(videotestsrc) has no property colour"));
  GPS_CHECK(g.elements().size() == 1 && g.header().next == 5);

  const std::string v = "videotestsrc_4";
  Ok(e.SetProperties(v, {{"num-buffers", "3"}, {"pattern", std::nullopt}}));
  GPS_CHECK(g.Find(v)->props == (doc::Values{{"num-buffers", "3"}}));
  Refused(e.SetProperties(v, {{"num-buffers", "9"}, {"stats", "1"}}),
          v + ".stats cannot be written");
  Refused(e.SetProperties(v, {{"colour", std::nullopt}}),
          "has no property colour");
  GPS_CHECK(g.Find(v)->props.at("num-buffers") == "3");
  g.Find(v)->props["old"] =
      "1";  // what the registry does not know any more can go
  Ok(e.SetProperties(v, {{"old", std::nullopt}}));
  g.Add(Graph::Element{"g", "gone", "", {}, {}, {}});
  Ok(e.SetProperties(
      "g", {{"anything", "1"}}));  // not installed: validation will say

  std::puts("-- parameters");
  Ok(e.Expose("frames", v, "num-buffers"));
  Ok(e.Expose("frames", v, "pattern"));
  GPS_CHECK(g.exposed().size() == 1 && g.exposed()[0].property == "pattern");
  Refused(e.Expose("x", v, "colour"), "has no property colour");
  Refused(e.Expose("x", "nobody", "colour"), "no element named nobody");
  for (const char* bad : {"", "a=b", "a\nb"}) {
    Refused(e.Expose(bad, v, "pattern"), "cannot be a parameter's name");
  }

  std::puts("-- append: new names, the same links");
  Graph other = With({"videotestsrc", "tee", "compositor"});
  other.Find("tee")->request_src["src_%u"] = 1;
  other.Add(Graph::Link{
      {"videotestsrc", "src", -1}, {"tee", "sink"}, "video/x-raw", {}});
  other.Add(Graph::Link{
      {"tee", "src_%u", 0}, {"compositor", "sink_%u"}, "", {{"xpos", "7"}}});
  const auto appended = e.Append(other);
  GPS_CHECK(std::holds_alternative<Editor::Added>(appended));
  const auto names = std::get<Editor::Added>(appended).names;
  GPS_CHECK(names == (std::vector<std::string>{"videotestsrc_5", "tee_6",
                                               "compositor_7"}) &&
            g.header().next == 8);
  GPS_CHECK_EQ(
      Links(g),
      std::string(
          "videotestsrc_5.src>tee_6.sink tee_6.src_%u#0>compositor_7.sink_%u"));
  GPS_CHECK(g.links()[0].caps == "video/x-raw" &&
            g.links()[1].sink_pad_props.at("xpos") == "7" &&
            Asked(g, "tee_6") == 1);
}

void References() {
  std::puts("-- references to templates that are there");
  Graph cam = With({"v1", "tee", "queue", "identity", "wavparse", "decodebin",
                    "compositor", "gone"});
  cam.Add(Graph::Link{{"v1", "src", -1}, {"tee", "sink"}, "", {}});
  cam.Add(
      Graph::Link{{"decodebin", "src_%u", 0}, {"identity", "sink"}, "", {}});
  cam.Add(Graph::Expose{"wide", "queue", "max-size-buffers"});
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

  Graph one = With({"queue"}), several = cam,
        g = With({"v1", "v2", "k1", "k2"});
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

  Ok(e.Connect({"v1", "", "one_1", ""}, ""));  // its one open pad
  Ok(e.Connect({"one_1", "", "several_cams_0", "queue.sink"}, ""));
  Refused(e.Connect({"one_1", "", "k1", ""}, ""),
          "one_1.queue.src is linked already");
  Refused(e.Connect({"v2", "", "several_cams_0", "queue.sink"}, ""),
          "several_cams_0.queue.sink is linked already");
  Refused(e.Connect({"several_cams_0", "src", "k1", ""}, ""),
          "several_cams_0 has no src pad src; it has queue.src, identity.src, "
          "wavparse.src, compositor.src");
  Refused(e.Connect({"several_cams_0", "tee.src_%u", "k1", ""}, ""),
          "has no src pad tee.src_%u");  // it would have to ask for it
  Refused(e.Connect({"several_cams_0", "", "k1", ""}, ""),
          "has several src pads, name one: queue.src, identity.src, "
          "compositor.src");
  Ok(e.Connect({"several_cams_0", "wavparse.src", "k1", ""}, ""));
  Ok(e.Connect({"v2", "", "several_cams_0", "compositor.sink_%u"}, ""));
  GPS_CHECK_EQ(
      Links(g),
      std::string(
          "v1.src>one_1.queue.sink one_1.queue.src>several_cams_0.queue.sink "
          "several_cams_0.wavparse.src#0>k1.sink "
          "v2.src>several_cams_0.compositor.sink_%u"));

  Ok(e.SetProperties("several_cams_0", {{"wide", "5"}}));
  {
    Graph copy = g;  // a reference twice: its parameters too
    const auto twin = Editor(copy, g_engine).Duplicate({"several_cams_0"});
    GPS_CHECK(std::holds_alternative<Editor::Added>(twin));
    const std::string* wide = copy.templates().back().Get("prop.wide");
    GPS_CHECK(copy.templates().size() == g.templates().size() + 1 && wide &&
              *wide == "5");
  }
  GPS_CHECK(*g.templates()[0].Get("prop.wide") == "5" &&
            g.templates()[0].keys.size() == 2);
  Refused(e.SetProperties("several_cams_0", {{"wide", "6"}, {"high", "1"}}),
          "has no parameter high");
  GPS_CHECK(*g.templates()[0].Get("prop.wide") == "5");
  Ok(e.SetProperties("several_cams_0", {{"wide", std::nullopt}}));
  GPS_CHECK(!g.templates()[0].Get("prop.wide"));
  Ok(e.Expose("w", "several_cams_0",
              "wide"));  // its parameter becomes the document's
  Ok(e.Expose("s", "several_cams_0", "identity.sync"));
  GPS_CHECK(g.exposed()[0].property == "queue.max-size-buffers" &&
            g.exposed()[1].property == "identity.sync");
  Refused(e.Expose("x", "several_cams_0", "sync"),
          "name its property as <element inside>.<property>");
}

}  // namespace

int main() {
  g_engine.Knows("videotestsrc", "<src", {"pattern", "num-buffers", "-stats"});
  for (const char* v : {"v1", "v2", "v3", "v4"}) g_engine.Knows(v, "<src");
  for (const char* k : {"k1", "k2", "k3", "fakesink"}) {
    g_engine.Knows(k, "sink", {"sync"});
  }
  for (const char* q : {"queue", "identity", "a", "b", "c"}) {
    g_engine.Knows(q, "sink|<src", {"max-size-buffers", "sync"});
  }
  g_engine.Knows("tee", "sink|<src_%u?");
  g_engine.Knows("decodebin", "sink|<src_%u~");
  g_engine.Knows("wavparse", "sink|<src~");
  g_engine.Knows("demux", "sink|<audio_%u~|<video_%u~");
  g_engine.Knows("multi", "sink");
  g_engine.Knows("compositor", "sink_%u?|<src");
  for (const char* p : {"xpos", "ypos"}) {
    g_engine.known["compositor"]
        .pad_templates[0]
        .pad_properties.emplace_back()
        .name = p;
  }
  for (auto& p : g_engine.known["compositor"].pad_templates[0].pad_properties) {
    p.writable = true;
  }
  g_engine.Knows("flvmux", "audio?|video?|<src");
  g_engine.Knows("overlay", "video_sink|text_sink|<src");
  g_engine.Knows("conf", "");  // a gstgpsconf element
  pads();
  Loops();
  Unlinking();
  Parts();
  Behind();
  Twice();
  Removing();
  References();
  Values();
  return testing::Finish("editrules_test");
}
