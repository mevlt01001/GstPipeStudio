// launchsyntax_test.cc – commands written, read, and read back from what was
// written. That GStreamer reads the same is gst.parse's test.
// SPDX-License-Identifier: MIT
#include "doc/launchsyntax/launchsyntax.h"

#include <cstddef>
#include <map>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "model/catalog/catalog.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "testing/check.h"

using gps::doc::Described;
using gps::doc::ImportedOf;
using gps::doc::LaunchMistake;
using gps::doc::LaunchOf;
using gps::doc::LaunchText;
using gps::doc::ReadLaunch;
using gps::model::Imported;
using gps::model::PadPresence;
using gps::model::PadTemplateInfo;
using gps::model::Plan;
using gps::testing::Contains;

namespace {

// "tee_1.src_%u#0 > queue_2.sink [caps]" of each link; "mistake: …" when it is
// not read.
std::string Links(const std::string& description) {
  const auto read = ReadLaunch(description);
  if (const auto* wrong = std::get_if<LaunchMistake>(&read)) {
    return "mistake: " + wrong->text;
  }
  std::string out;
  const Imported made = ImportedOf(std::get<Described>(read));
  for (const Plan::Link& l : made.plan.links) {
    if (!out.empty()) out += ", ";
    out += DisplayName(l.src) + " > " + DisplayName(l.sink);
  }
  return out;
}

// The value of the first element's property as the description means it.
std::string Value(const std::string& written) {
  const auto read = ReadLaunch("fakesrc location=" + written + " ! fakesink");
  if (const auto* wrong = std::get_if<LaunchMistake>(&read)) return wrong->text;
  return std::get<Described>(read).elements[0].props.at("location");
}

void Written() {
  Plan plan;
  plan.elements = {{"cam", "videotestsrc", {{"pattern", "ball"}}, {}},
                   {"tee_1", "tee", {}, {{"src_%u", 2}}},
                   {"queue_2", "queue", {}, {}},
                   {"queue_3", "queue", {}, {}},
                   {"mix", "compositor", {}, {}},
                   {"out", "filesink", {{"location", "my file.mp4"}}, {}}};
  plan.links = {
      {{"cam", "src", -1},
       {"tee_1", "sink"},
       "video/x-raw(memory:NVMM), width=(int)640, framerate=(fraction)30/1, "
       "format=(string)NV12",
       {}},
      {{"tee_1", "src_%u", 0}, {"queue_2", "sink"}, "", {}},
      {{"tee_1", "src_%u", 1}, {"queue_3", "sink"}, "video/x-raw", {}},
      {{"queue_2", "src", -1}, {"mix", "sink_%u"}, "", {{"xpos", "320"}}},
      {{"queue_3", "src", -1}, {"mix", "sink_%u"}, "", {}},
      {{"mix", "src", -1}, {"out", "sink"}, "", {}}};
  const LaunchText text = LaunchOf(plan);
  GPS_CHECK_EQ(text.text, std::string(R"(gst-launch-1.0 \
  videotestsrc pattern=ball ! \
    'video/x-raw(memory:NVMM),width=640,framerate=30/1,format=NV12' ! \
    tee name=tee_1 ! \
    queue ! mix.sink_0 \
  tee_1. ! video/x-raw ! \
    queue ! mix.sink_1 \
  compositor name=mix sink_0::xpos=320 ! \
    filesink location="my file.mp4")"));
  GPS_CHECK(text.left_out.empty());

  // One chain is not set in; a pad that exists only in the file is named.
  plan.elements = {{"demux", "qtdemux", {}, {}}, {"out", "fakesink", {}, {}}};
  plan.links = {{{"demux", "video_%u", 0}, {"out", "sink"}, "", {}}};
  plan.params = {{"where", "out", "location"}};
  const LaunchText one = LaunchOf(plan);
  GPS_CHECK_EQ(one.text, std::string("gst-launch-1.0 \\\n  qtdemux name=demux"
                                     " \\\n  demux.video_0 ! fakesink"));
  GPS_CHECK(one.left_out.size() == 1 && Contains(one.left_out[0], "where"));
  GPS_CHECK_EQ(LaunchOf(Plan{}).text, std::string());

  // gst-launch-1.0 reads no value that ends in a backslash.
  plan = {};
  plan.elements = {{"a", "filesrc", {{"location", "C:\\"}}, {}}};
  const LaunchText lost = LaunchOf(plan);
  GPS_CHECK_EQ(lost.text, std::string("gst-launch-1.0 \\\n  filesrc"));
  GPS_CHECK(lost.left_out.size() == 1 &&
            Contains(lost.left_out[0], "location"));
}

// Some of GStreamer's elements as they are installed: in its order, and with
// what the pads say they carry; "" is anything.
std::vector<PadTemplateInfo> Installed(const std::string& factory) {
  struct Pad {
    const char* name;
    std::vector<std::string> media = {};
  };
  static const std::map<std::string, std::vector<Pad>> kElements{
      {"qtdemux", {{"sink"}, {"subtitle_%u"}, {"audio_%u"}, {"video_%u"}}},
      {"tsdemux",
       {{"sink"},
        {"private_%01x_%05x"},
        {"audio_%01x_%05x", {"audio/mpeg", "audio/x-opus"}},
        {"video_%01x_%05x", {"video/x-h264", "image/x-jpc"}}}},
      {"rtpbin",
       {{"recv_rtp_sink_%u", {"application/x-rtp"}},
        {"send_fec_src_%u_%u", {"application/x-rtp"}},
        {"recv_rtp_src_%u_%u_%u", {"application/x-rtp"}}}},
      {"rtph264depay",
       {{"sink", {"application/x-rtp"}}, {"src", {"video/x-h264"}}}},
      {"jpegdec", {{"sink", {"image/jpeg"}}, {"src", {"video/x-raw"}}}},
      {"decodebin", {{"sink"}, {"src_%u"}}},
      {"rtpptdemux", {{"sink"}, {"src_%u"}}},
      {"rtpssrcdemux",
       {{"sink"},
        {"rtcp_src_%u", {"application/x-rtcp"}},
        {"src_%u", {"application/x-rtp"}}}},
      {"rtpjitterbuffer",
       {{"sink_rtcp", {"application/x-rtcp"}},
        {"sink", {"application/x-rtp"}},
        {"src", {"application/x-rtp"}}}},
      {"multiqueue", {{"sink_%u"}, {"src_%u"}}},
      {"capsfilter", {{"sink"}, {"src"}}},
      {"queue", {{"sink"}, {"src"}}},
      {"videoconvert", {{"sink", {"video/x-raw"}}, {"src", {"video/x-raw"}}}},
      {"subtitleoverlay", {{"video_sink"}, {"subtitle_sink"}, {"src"}}},
      {"textoverlay",
       {{"video_sink", {"video/x-raw"}},
        {"text_sink", {"text/x-raw"}},
        {"src", {"video/x-raw"}}}}};
  std::vector<PadTemplateInfo> pads;
  const auto known = kElements.find(factory);
  if (known == kElements.end()) return pads;
  for (const Pad& pad : known->second) {
    PadTemplateInfo& t = pads.emplace_back();
    t.name = pad.name;
    t.is_src = !Contains(t.name, "sink");
    const bool asked_for = t.name == "sink_rtcp";
    t.presence = asked_for                ? PadPresence::kRequest
                 : !Contains(t.name, "%") ? PadPresence::kAlways
                 : t.is_src               ? PadPresence::kSometimes
                                          : PadPresence::kRequest;
    for (const std::string& media : pad.media) {
      t.structures.emplace_back().media = media;
    }
  }
  return pads;
}

// Which pads of a demuxer, or of another element that makes them while it
// plays, a command means.
void Demuxed() {
  const auto srcs = [](const std::string& launch) {
    const auto read = ReadLaunch(launch);
    std::string out;
    for (const auto& l :
         ImportedOf(std::get<Described>(read), Installed).plan.links) {
      if (!Contains(l.src.template_name, "%")) continue;
      out += (out.empty() ? "" : " ") + l.src.template_name + "#" +
             std::to_string(l.src.ordinal);
    }
    return out;
  };
  // qtdemux does not say what its pads carry: their names tell, and else the
  // picture is meant.
  GPS_CHECK_EQ(srcs("qtdemux ! queue ! h264parse"), "video_%u#0");
  GPS_CHECK_EQ(srcs("qtdemux ! queue ! aacparse"), "audio_%u#0");
  GPS_CHECK_EQ(srcs("qtdemux ! jpegdec"), "video_%u#0");
  GPS_CHECK_EQ(srcs("qtdemux ! image/jpeg ! queue"), "video_%u#0");
  // Nobody says what is wanted: the picture, then what is left.
  GPS_CHECK_EQ(srcs("qtdemux name=d ! queue d. ! queue"),
               "video_%u#0 audio_%u#0");
  GPS_CHECK_EQ(srcs("tsdemux ! queue ! fakesink"), "video_%01x_%05x#0");
  // What is wanted behind a decoder is not what is wanted before it.
  GPS_CHECK_EQ(srcs("tsdemux ! decodebin ! videoconvert"),
               "video_%01x_%05x#0 src_%u#0");
  // The one place that is left takes subtitles.
  for (const char* const overlay : {"subtitleoverlay", "textoverlay"}) {
    GPS_CHECK_EQ(srcs("qtdemux name=d ! queue ! videoconvert ! " +
                      std::string(overlay) + " name=o d. ! queue ! o."),
                 "video_%u#0 subtitle_%u#0");
  }
  // What goes in to be received comes out as received.
  GPS_CHECK_EQ(srcs("rtpbin name=r udpsrc ! r.recv_rtp_sink_0 "
                    "r. ! rtph264depay"),
               "recv_rtp_src_%u_%u_%u#0");
}

// The same, one word for each link in the text's order; "?" where it is told
// that the pad is only a guess.
void Meant() {
  const auto pads = [](const std::string& launch) {
    const auto read = ReadLaunch(launch);
    std::string out;
    for (const auto& joined :
         PadsJoined(std::get<Described>(read), Installed)) {
      if (joined.src.ordinal < 0) continue;
      out += (out.empty() ? "" : " ") + joined.src.template_name + "#" +
             std::to_string(joined.src.ordinal) + (joined.guess ? "?" : "");
    }
    return out;
  };
  // Which pad it is, the name tells: it is that one, not the first to come.
  GPS_CHECK_EQ(pads("tsdemux name=d d.audio_0_00043 ! queue ! fakesink"),
               "audio_0_00043#0");
  GPS_CHECK_EQ(pads("rtpptdemux name=d d.src_96 ! queue"), "src_96#0");
  GPS_CHECK_EQ(pads("qtdemux name=d d.audio_1 ! queue"), "audio_%u#1");
  // A pad that is named, or needed, further on is not given away before.
  GPS_CHECK_EQ(pads("qtdemux name=d d. ! queue ! fakesink "
                    "d. ! queue ! h264parse"),
               "audio_%u#0? video_%u#0");
  GPS_CHECK_EQ(pads("qtdemux name=d d.audio_1 ! queue ! fakesink "
                    "d. ! queue ! aacparse"),
               "audio_%u#1 audio_%u#0");
  // Whoever wants a film's subtitles names them.
  GPS_CHECK_EQ(pads("qtdemux name=d d. ! queue d. ! queue d. ! queue"),
               "video_%u#0? audio_%u#0? audio_%u#1?");
  // What is wanted is told behind the second branch, or behind a filter.
  GPS_CHECK_EQ(pads("qtdemux ! tee name=t t. ! queue ! fakesink "
                    "t. ! queue ! aacparse"),
               "audio_%u#0 src_%u#0 src_%u#1");
  GPS_CHECK_EQ(pads("qtdemux ! capsfilter caps=audio/mpeg ! fakesink"),
               "audio_%u#0");
  // What goes in second comes out second.
  GPS_CHECK_EQ(pads("qtdemux name=d ! multiqueue name=q ! h264parse "
                    "d. ! q. q. ! aacparse"),
               "video_%u#0 src_%u#0 audio_%u#0 src_%u#1");
  // Which goes in first only the film tells, so what is src_0 too.
  GPS_CHECK_EQ(pads("qtdemux name=d multiqueue name=q d.video_0 ! q. "
                    "d.audio_0 ! q. q.src_0 ! queue"),
               "video_%u#0 audio_%u#0 src_%u#0?");
  GPS_CHECK_EQ(pads("qtdemux name=d multiqueue name=q d.audio_0 ! q. "
                    "d.video_0 ! q. q.src_0 ! h264parse"),
               "audio_%u#0 video_%u#0 src_%u#0?");
  // The kind settles it, but not between two of a kind.
  GPS_CHECK_EQ(pads("qtdemux name=d multiqueue name=q d.video_0 ! q. "
                    "d.audio_0 ! q. q.src_1 ! aacparse q.src_0 ! h264parse"),
               "video_%u#0 audio_%u#0 src_%u#1 src_%u#0");
  GPS_CHECK_EQ(pads("qtdemux name=d multiqueue name=q d.audio_1 ! q. "
                    "d.audio_0 ! q. q.src_0 ! aacparse"),
               "audio_%u#1 audio_%u#0 src_%u#0?");
  GPS_CHECK_EQ(pads("qtdemux name=d multiqueue name=q d.video_0 ! q.sink_0 "
                    "d.audio_0 ! q.sink_1 q.src_0 ! queue"),
               "video_%u#0 audio_%u#0 src_%u#0");
  // Both pairs of pads fit: the one that is always there.
  GPS_CHECK_EQ(pads("rtpssrcdemux ! rtpjitterbuffer"), "src_%u#0");
  // decodebin's pads say nothing: the picture comes first in most films.
  GPS_CHECK_EQ(pads("decodebin name=d d. ! queue ! audioconvert "
                    "d. ! queue ! videoconvert"),
               "src_%u#1 src_%u#0");
  GPS_CHECK_EQ(pads("decodebin ! audioconvert"), "src_%u#0?");
  GPS_CHECK_EQ(pads("decodebin ! videoconvert"), "src_%u#0");
  // One that is asked for by its own name counts too, but may come second.
  GPS_CHECK_EQ(pads("tsdemux name=d d.audio_0_0042 ! queue ! aacparse d. ! "
                    "queue ! mpegaudioparse"),
               "audio_0_0042#0 audio_%01x_%05x#1?");
  // Only sound goes in: only sound comes out.
  GPS_CHECK_EQ(pads("qtdemux name=d d.audio_0 ! queue ! decodebin ! "
                    "audioconvert"),
               "audio_%u#0 src_%u#0");
}

void Read() {
  GPS_CHECK_EQ(Links("videotestsrc ! tee name=t ! queue ! fakesink "
                     "t. ! queue ! fakesink t.src_4 ! fakesink"),
               std::string("videotestsrc_0.src > tee_1.sink, "
                           "tee_1.src_%u#0 > queue_2.sink, "
                           "tee_1.src_%u#1 > queue_4.sink, "
                           "tee_1.src_%u#2 > fakesink_6.sink, "
                           "queue_2.src > fakesink_3.sink, "
                           "queue_4.src > fakesink_5.sink"));
  // A name before the element that has it; the pads that such an element
  // usually has; sound and picture told apart.
  GPS_CHECK_EQ(Links("filesrc ! qtdemux name=d d. ! avdec_h264 ! mux. "
                     "d. ! avdec_aac ! mux. mp4mux name=mux ! filesink"),
               std::string("filesrc_0.src > qtdemux_1.sink, "
                           "qtdemux_1.video_%u#0 > avdec_h264_2.sink, "
                           "qtdemux_1.audio_%u#0 > avdec_aac_3.sink, "
                           "avdec_h264_2.src > mp4mux_4.video_%u, "
                           "avdec_aac_3.src > mp4mux_4.audio_%u, "
                           "mp4mux_4.src > filesink_5.sink"));
  Demuxed();
  Meant();
  GPS_CHECK_EQ(Links("rtspsrc ! rtph264depay ! timeoverlay ! fakesink"),
               std::string("rtspsrc_0.stream_%u#0 > rtph264depay_1.sink, "
                           "rtph264depay_1.src > timeoverlay_2.video_sink, "
                           "timeoverlay_2.src > fakesink_3.sink"));
  // An element nobody knows.
  GPS_CHECK_EQ(Links("mysrc ! mything name=m m. ! fakesink m. ! fakesink"),
               std::string("mysrc_0.src > mything_1.sink, "
                           "mything_1.src_%u#0 > fakesink_2.sink, "
                           "mything_1.src_%u#1 > fakesink_3.sink"));
  // Brackets are only round what they hold.
  GPS_CHECK_EQ(Links("videotestsrc ! ( name=b queue ! identity ) ! fakesink"),
               std::string("videotestsrc_0.src > queue_1.sink, "
                           "queue_1.src > identity_2.sink, "
                           "identity_2.src > fakesink_3.sink"));

  const auto read = ReadLaunch(
      "videotestsrc!video/x-raw, width = 640 , a=\"b c\" ! "
      "compositor name = mix sink_0::xpos=3 bad_9::xpos=1 ! fakesink");
  const Imported made = ImportedOf(std::get<Described>(read));
  GPS_CHECK_EQ(made.plan.elements.size(), std::size_t{3});
  GPS_CHECK_EQ(made.plan.links[0].caps,
               std::string("video/x-raw, width = 640 , a=\"b c\""));
  GPS_CHECK_EQ(made.plan.links[0].sink_pad_props.at("xpos"), std::string("3"));
  GPS_CHECK_EQ(made.request_sink.at("compositor_1").at("sink_%u"), 1);
  GPS_CHECK(made.warnings.size() == 1 &&
            Contains(made.warnings[0], "bad_9::xpos"));

  GPS_CHECK_EQ(Value("plain"), std::string("plain"));
  GPS_CHECK_EQ(Value("\"two words\""), std::string("two words"));
  GPS_CHECK_EQ(Value("two\\ words"), std::string("two words"));
  GPS_CHECK_EQ(Value(R"("a \"b\" \\ c")"), std::string(R"(a "b" \ c)"));
  GPS_CHECK_EQ(Value("\"\""), std::string());
}

void Mistakes() {
  const std::vector<std::pair<std::string, std::string>> cases = {
      {"videotestsrc !", "missing behind this !"},
      {"! fakesink", "Nothing stands before this !"},
      {"videotestsrc ! ! fakesink", "missing between two !"},
      {"videotestsrc ! t. fakesink", "No element has this name"},
      {"tee name=t t. fakesink", "needs a ! after it"},
      {"videotestsrc ! ( queue", "never closed"},
      {"videotestsrc ) ! fakesink", "closes nothing"},
      {"filesrc location=\"a ! fakesink", "quote is never closed"},
      {"videotestsrc ! video/x-raw", "another ! behind them"},
      {"pattern=ball ! fakesink", "no element stands before it"},
      {"tee name=a tee name=a", "Two elements have this name"},
      {"videotestsrc ? fakesink", "does not belong here, at \"? fakesink\""},
  };
  for (const auto& [text, words] : cases) {
    const std::string got = Links(text);
    if (!Contains(got, "mistake: ") || !Contains(got, words)) {
      GPS_CHECK_EQ(text + ": " + got, words);
    }
  }
}

}  // namespace

int main() {
  Written();
  Read();
  Mistakes();
  return gps::testing::Finish("launchsyntax_test");
}
