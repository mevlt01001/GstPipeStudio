// parse_test.cc – descriptions read back as plans.
// SPDX-License-Identifier: MIT
#include "gst/parse/parse.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <variant>
#include <vector>

#include <gst/gst.h>

#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "os/files/files.h"
#include "testing/check.h"

namespace gst = gps::gst;
namespace model = gps::model;
using gps::testing::Contains;

namespace {

model::Imported Parsed(const std::string& text, std::int64_t probe_ms = 0) {
  auto r = gst::ParseLaunch(text, probe_ms);
  if (auto* why = std::get_if<std::string>(&r)) {
    std::printf("   %s -> %s\n", text.c_str(), why->c_str());
  }
  GPS_CHECK(std::holds_alternative<model::Imported>(r));
  return std::holds_alternative<model::Imported>(r)
             ? std::get<model::Imported>(r)
             : model::Imported{};
}

std::string Refused(const std::string& text) {
  auto r = gst::ParseLaunch(text, 0);
  GPS_CHECK(std::holds_alternative<std::string>(r));
  return std::holds_alternative<std::string>(r) ? std::get<std::string>(r) : "";
}

const model::Plan::Element& Only(const model::Plan& plan,
                                 const std::string& factory) {
  static const model::Plan::Element kNone;
  const model::Plan::Element* found = nullptr;
  for (const auto& e : plan.elements) {
    if (e.factory == factory) found = &e;
  }
  GPS_CHECK(found != nullptr);
  return found ? *found : kNone;
}

std::string Prop(const model::Plan& plan, const std::string& factory,
                 const std::string& name) {
  const auto& props = Only(plan, factory).props;
  const auto found = props.find(name);
  return found == props.end() ? "(not written)" : found->second;
}

std::string LinkText(const model::Plan::Link& l) {
  return model::DisplayName(l.src) + " -> " + model::DisplayName(l.sink);
}

// To its end, by GStreamer itself: it writes a file.
void Play(const std::string& launch) {
  GstElement* writes = gst_parse_launch(launch.c_str(), nullptr);
  GPS_CHECK(writes != nullptr);
  if (!writes) return;
  gst_element_set_state(writes, GST_STATE_PLAYING);
  GstBus* bus = gst_element_get_bus(writes);
  GstMessage* end = gst_bus_timed_pop_filtered(
      bus, 10 * GST_SECOND,
      static_cast<GstMessageType>(GST_MESSAGE_EOS | GST_MESSAGE_ERROR));
  GPS_CHECK(end && GST_MESSAGE_TYPE(end) == GST_MESSAGE_EOS);
  if (end) gst_message_unref(end);
  gst_object_unref(bus);
  gst_element_set_state(writes, GST_STATE_NULL);
  gst_object_unref(writes);
}

}  // namespace

int main(int argc, char** argv) {
  gst_init(&argc, &argv);

  std::puts("-- properties, links, document names in flow order");
  auto p = Parsed(
      "videotestsrc is-live=true name=my-cam ! queue name=cam.0 ! fakesink "
      "sync=false");
  GPS_CHECK(p.plan.elements.size() == 3 && p.plan.links.size() == 2 &&
            p.next == 3 && !p.native_name.empty() && p.warnings.empty());
  GPS_CHECK(Only(p.plan, "videotestsrc").name == "videotestsrc_0" &&
            Only(p.plan, "queue").name == "queue_1");
  GPS_CHECK((Only(p.plan, "videotestsrc").props ==
             std::map<std::string, std::string>{{"is-live", "true"}}));
  GPS_CHECK_EQ(Only(p.plan, "fakesink").props.at("sync"), std::string("false"));
  if (p.plan.links.size() == 2) {
    GPS_CHECK_EQ(LinkText(p.plan.links[0]),
                 std::string("videotestsrc_0.src -> queue_1.sink"));
  }
  GPS_CHECK(!model::Check(p.plan));

  std::puts(
      "-- a string is taken as it is, caps without quoting, a capsfilter takes "
      "a number");
  p = Parsed("filesrc location=\"/tmp/a b\\\"c.mp4\" ! fakesink");
  GPS_CHECK_EQ(Only(p.plan, "filesrc").props.at("location"),
               std::string("/tmp/a b\"c.mp4"));
  p = Parsed(
      "GST_PLUGIN_PATH=/tmp gst-launch-1.0 -e \\\n videotestsrc ! "
      "video/x-raw,format=RGBA,width=640 ! fakesink");
  GPS_CHECK_EQ(Only(p.plan, "capsfilter").name, std::string("capsfilter_1"));
  const std::string caps = Only(p.plan, "capsfilter").props.at("caps");
  GPS_CHECK(Contains(caps, "format=(string)RGBA") && !Contains(caps, "\\"));

  std::puts(
      "-- Request pads: tee's two src pads, the mixer's sink pads in order, "
      "flvmux by its own name");
  p = Parsed(
      "videotestsrc ! tee name=t t. ! queue ! fakesink t. ! queue ! fakesink");
  GPS_CHECK(p.plan.links.size() == 5 &&
            Only(p.plan, "tee").request_src.at("src_%u") == 2);
  std::string mixer = "compositor name=mix ! fakesink";
  for (int i = 0; i < 6; ++i) {
    mixer += " videotestsrc pattern=" + std::to_string(i) + " ! mix.sink_" +
             std::to_string(i);
  }
  p = Parsed(mixer);
  GPS_CHECK(
      (p.request_sink == std::map<std::string, std::map<std::string, int>>{
                             {"compositor_6", {{"sink_%u", 6}}}}));
  GPS_CHECK_EQ(p.plan.links.size(), size_t(7));
  for (size_t i = 0; i < 6 && i < p.plan.links.size(); ++i) {
    GPS_CHECK_EQ(
        LinkText(p.plan.links[i]),
        "videotestsrc_" + std::to_string(i) + ".src -> compositor_6.sink_%u");
  }
  p = Parsed("audiotestsrc ! alawenc ! flvmux ! fakesink");
  GPS_CHECK(
      p.request_sink.empty());  // "audio" is no template: its link names it
  GPS_CHECK_EQ(LinkText(p.plan.links[1]),
               std::string("alawenc_1.src -> flvmux_2.audio"));
  for (const auto& l : p.plan.links) {
    GPS_CHECK(l.sink_pad_props.empty());  // nobody wrote on a pad
  }

  p = Parsed("videotestsrc ! input-selector ! fakesink");
  GPS_CHECK_EQ(LinkText(p.plan.links[1]),
               std::string("input_selector_1.src -> fakesink_2.sink"));

  std::puts("-- what nobody wrote is not there, and flags are read as words");
  p = Parsed(
      "rtspsrc location=rtsp://a/b protocols=tcp ! videoconvert ! "
      "autovideosink");
  GPS_CHECK(Only(p.plan, "videoconvert").props.empty() &&
            Only(p.plan, "autovideosink").props.empty());
  GPS_CHECK((Only(p.plan, "rtspsrc").props ==
             std::map<std::string, std::string>{{"location", "rtsp://a/b"},
                                                {"protocols", "tcp"}}));

  std::puts("-- more than ten branches stay in the order of their numbers");
  std::string many = "videotestsrc ! tee name=t";
  for (int i = 0; i < 12; ++i) {
    many +=
        " t. ! identity sleep-time=" + std::to_string(i + 1) + " ! fakesink";
  }
  p = Parsed(many);
  for (const model::Plan::Link& l : p.plan.links) {
    if (l.src.template_name != "src_%u") continue;
    const auto to =
        std::find_if(p.plan.elements.begin(), p.plan.elements.end(),
                     [&](const auto& e) { return e.name == l.sink.element; });
    GPS_CHECK_EQ(to->props.at("sleep-time"), std::to_string(l.src.ordinal + 1));
  }

  std::puts(
      "-- what was written is kept: against a misleading default, and on the "
      "mixer's pads");
  p = Parsed("videotestsrc ! fakesink sync=true");
  GPS_CHECK_EQ(Prop(p.plan, "fakesink", "sync"), std::string("true"));
  p = Parsed("videotestsrc ! fakesink sync=false");  // its declared default is
                                                     // true: a reader of the
                                                     // document must not guess
  GPS_CHECK_EQ(Prop(p.plan, "fakesink", "sync"), std::string("false"));
  p = Parsed(
      "compositor name=mix sink_1::xpos=100 sink_1::alpha=0.5 ! fakesink "
      "videotestsrc ! mix.sink_0 videotestsrc ! mix.sink_1");
  GPS_CHECK(p.plan.links.size() == 3 && p.warnings.empty());
  if (p.plan.links.size() == 3) {
    GPS_CHECK(
        p.plan.links[0].sink_pad_props.empty() &&
        p.plan.links[2]
            .sink_pad_props.empty());  // the pads' own zorder is not noise
    GPS_CHECK((
        p.plan.links[1].sink_pad_props ==
        std::map<std::string, std::string>{{"alpha", "0.5"}, {"xpos", "100"}}));
  }
  // sink_1 was made first, below sink_0; the plan makes them the other way
  // round and so must say it
  p = Parsed(
      "compositor name=mix ! fakesink videotestsrc name=b ! mix.sink_1 "
      "videotestsrc name=a ! mix.sink_0");
  if (p.plan.links.size() == 3) {
    const auto below = p.plan.links[1].sink_pad_props,
               above = p.plan.links[0].sink_pad_props;
    GPS_CHECK(above.count("zorder") && above.at("zorder") == "2" &&
              below.count("zorder") && below.at("zorder") == "1");
  }

  std::puts("-- a probe brings decodebin's link; without one it is the text's");
  const std::string decode =
      "videotestsrc num-buffers=30 ! jpegenc ! decodebin ! fakesink";
  GPS_CHECK(Parsed(decode).plan == Parsed(decode, 2000).plan);
  p = Parsed(decode, 2000);
  GPS_CHECK_EQ(p.plan.links.size(), size_t(3));
  GPS_CHECK_EQ(LinkText(p.plan.links.back()),
               std::string("decodebin_2.src_%u#0 -> fakesink_3.sink"));
  GPS_CHECK_EQ(Only(p.plan, "videotestsrc").props.at("num-buffers"),
               std::string("30"));
  p = Parsed("filesrc location=/nonexistent/x ! decodebin ! fakesink", 2000);
  GPS_CHECK(p.plan.elements.size() == 3 && p.plan.links.size() == 2 &&
            !p.warnings.empty());
  for (const auto& w : p.warnings) GPS_CHECK(Contains(w, "probe"));

  std::puts("-- a multiqueue's outputs stay with their inputs");
  {
    // The sound comes first out of this film, the picture is written first.
    const gps::os::TempFolder tmp("gps-parse");
    const std::string film = tmp.path() + "/a.mov";
    Play("qtmux name=m ! filesink location=" + film +
         " audiotestsrc num-buffers=20 ! audioconvert ! alawenc ! m.audio_0 "
         "videotestsrc num-buffers=10 ! jpegenc ! m.video_0");
    for (const char* inputs : {"d.video_0 ! q.sink_0 d.audio_0 ! q.sink_1 ",
                               "d.audio_0 ! q.sink_1 d.video_0 ! q.sink_0 ",
                               "d.video_0 ! jpegparse ! q.sink_0 "
                               "d.audio_0 ! q.sink_1 "}) {
      for (const std::int64_t probe_ms : {0, 1000}) {
        p = Parsed("filesrc location=" + film +
                       " ! qtdemux name=d multiqueue name=q " + inputs +
                       "q.src_0 ! jpegdec ! fakesink q.src_1 ! alawdec ! "
                       "fakesink",
                   probe_ms);
        std::map<std::string, int> number;  // of the src pad, by its decoder
        std::vector<std::string> asked;     // what goes in, as it is asked for
        for (const bool late : {false, true}) {
          for (const auto& l : p.plan.links) {
            if (l.sink.name != "sink_%u" || (l.src.ordinal >= 0) != late) {
              continue;
            }
            asked.push_back(l.src.template_name);
          }
        }
        for (const auto& l : p.plan.links) {
          if (Contains(l.src.element, "multiqueue")) {
            number[l.sink.element.substr(0, 4)] = l.src.ordinal;
          }
        }
        GPS_CHECK_EQ(asked.size(), size_t(2));
        if (asked.size() != 2) continue;
        GPS_CHECK(
            Contains(asked[static_cast<size_t>(number["alaw"])], "audio"));
        GPS_CHECK_EQ(number["jpeg"], 1 - number["alaw"]);
      }
    }
  }

  std::puts("-- pads that come by themselves count as they come");
  {
    // An Ogg stream's pad is named after a random number: of eight files some
    // name the picture after the sound, which comes second.
    const gps::os::TempFolder tmp("gps-parse");
    const std::string ogg = tmp.path() + "/a.ogg";
    for (int i = 0; i < 8; ++i) {
      Play("oggmux name=m ! filesink location=" + ogg +
           " videotestsrc num-buffers=10 ! theoraenc ! m. "
           "audiotestsrc num-buffers=10 ! audioconvert ! vorbisenc ! m.");
      std::vector<std::string> came;
      GstElement* reads = gst_parse_launch(
          ("filesrc location=" + ogg + " ! oggdemux name=d").c_str(), nullptr);
      GstElement* demux = gst_bin_get_by_name(GST_BIN(reads), "d");
      g_signal_connect(
          demux, "pad-added",
          G_CALLBACK(+[](GstElement*, GstPad* pad, gpointer to) {
            GstCaps* caps = gst_pad_get_current_caps(pad);
            static_cast<std::vector<std::string>*>(to)->push_back(
                gst_structure_get_name(gst_caps_get_structure(caps, 0)));
            gst_caps_unref(caps);
          }),
          &came);
      gst_element_set_state(reads, GST_STATE_PAUSED);
      for (int wait = 0; wait < 200 && came.size() < 2; ++wait) {
        g_usleep(10'000);
      }
      gst_element_set_state(reads, GST_STATE_NULL);
      gst_object_unref(demux);
      gst_object_unref(reads);
      GPS_CHECK_EQ(came.size(), size_t(2));
      if (came.size() < 2) break;
      p = Parsed("filesrc location=" + ogg +
                     " ! oggdemux name=d d. ! queue ! theoradec ! fakesink "
                     "d. ! queue ! vorbisdec ! fakesink",
                 1000);
      std::map<std::string, std::string> goes;  // the queue, to its decoder
      for (const auto& l : p.plan.links) goes[l.src.element] = l.sink.element;
      for (const auto& l : p.plan.links) {
        if (l.src.ordinal < 0) continue;
        const std::string decoder = goes[l.sink.element];
        GPS_CHECK_EQ(
            came.at(static_cast<size_t>(l.src.ordinal)),
            std::string(Contains(decoder, "theora") ? "video/x-theora"
                                                    : "audio/x-vorbis"));
      }
    }
  }

  std::puts("-- one element alone, a bin of an element's own included");
  p = Parsed("videotestsrc num-buffers=2");
  GPS_CHECK(p.plan.elements.size() == 1 &&
            Only(p.plan, "videotestsrc").name == "videotestsrc_0");
  p = Parsed("decodebin", 100);
  GPS_CHECK(p.plan.elements.size() == 1 &&
            Only(p.plan, "decodebin").name == "decodebin_0");

  std::puts("-- no pipeline");
  GPS_CHECK_EQ(Refused(" \n"), std::string("pipeline description is empty"));
  GPS_CHECK(!Refused("videotestsrc no-such-property=1 ! fakesink").empty());
  GPS_CHECK(
      Contains(Refused("videotestsrc ! ! fakesink"), "missing between two !"));

  std::puts("-- brackets are only round what they hold");
  GPS_CHECK(Parsed("videotestsrc ! ( identity ! queue ) ! fakesink").plan ==
            Parsed("videotestsrc ! identity ! queue ! fakesink").plan);
  GPS_CHECK_EQ(Parsed("( videotestsrc ! fakesink )").plan.elements.size(),
               size_t(2));  // around everything it is the pipeline
  GPS_CHECK(model::Check(Parsed("queue name=q ! identity ! q.").plan)
                .has_value());  // read as it is; its user refuses it
  return gps::testing::Finish("parse_test");
}
