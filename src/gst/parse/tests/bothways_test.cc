// bothways_test.cc – the text alone says what GStreamer makes of it, and a
// pipeline written as a command is the same pipeline again.
// SPDX-License-Identifier: MIT
#include <cstdio>
#include <map>
#include <string>
#include <variant>
#include <vector>

#include <gst/gst.h>

#include "doc/importing/importing.h"
#include "doc/launchsyntax/launchsyntax.h"
#include "doc/launchtext/launchtext.h"
#include "doc/planning/planning.h"
#include "gst/parse/parse.h"
#include "gst/registry/registry.h"
#include "gst/value/caps.h"
#include "model/caps/caps.h"
#include "model/catalog/catalog.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "testing/check.h"

namespace doc = gps::doc;
namespace gst = gps::gst;
namespace model = gps::model;

namespace {

// The plan as lines, its elements numbered as they come, so that two readers
// can be compared. values: with what the properties are; GStreamer writes true
// for the text's 1.
std::string Lines(const model::Imported& imported, bool values) {
  const auto planned = doc::PlanOf(doc::GraphOf(imported));
  if (const auto* why = std::get_if<model::PlanError>(&planned)) {
    return "no plan: " + why->message;
  }
  const auto& plan = std::get<model::Plan>(planned);
  std::map<std::string, std::string> names;
  std::string out;
  for (const model::Plan::Element& e : plan.elements) {
    names[e.name] = e.factory + std::to_string(names.size());
    out += names[e.name];
    for (const auto& [name, value] : e.props) {
      out += " " + name + (values ? "=" + value : "");
    }
    for (const auto& [pad, count] : e.request_src) {
      out += " " + pad + "*" + std::to_string(count);
    }
    out += "\n";
  }
  for (const model::Plan::Link& l : plan.links) {
    const auto caps = gst::ParseCaps(l.caps);
    const auto* known = std::get_if<model::ParsedCaps>(&caps);
    out += "  " + names[l.src.element] + "." + PadText(l.src) + " > " +
           names[l.sink.element] + "." + l.sink.name + " " +
           (known ? known->text : l.caps);
    for (const auto& [name, value] : l.sink_pad_props) {
      out += " " + name + (values ? "=" + value : "");
    }
    out += "\n";
  }
  return out;
}

std::vector<model::PadTemplateInfo> TemplatesOf(const std::string& factory) {
  const auto info = gst::Factory(factory);
  const auto* known = std::get_if<model::FactoryInfo>(&info);
  return known ? known->pad_templates : std::vector<model::PadTemplateInfo>{};
}

void BothWays(const std::string& text) {
  const auto parsed = gst::ParseLaunch(text, 0);
  if (const auto* why = std::get_if<std::string>(&parsed)) {
    GPS_CHECK_EQ(text + ": " + *why, std::string("a pipeline"));
    return;
  }
  const auto& built = std::get<model::Imported>(parsed);
  const std::string lines = Lines(built, true);
  for (const std::string& factory : built.not_installed) {
    std::printf("not here, read from the text: %s\n", factory.c_str());
  }

  // The text alone, and with the pads such elements usually have.
  const auto read = doc::ReadLaunch(doc::NormalizeLaunch(text));
  const auto* described = std::get_if<doc::Described>(&read);
  GPS_CHECK(described != nullptr);
  if (!described) return;
  const std::string names = Lines(built, false);
  GPS_CHECK_EQ(Lines(doc::ImportedOf(*described, TemplatesOf), false), names);
  GPS_CHECK_EQ(Lines(doc::ImportedOf(*described), false), names);

  // Written, and read again.
  const auto planned = doc::PlanOf(doc::GraphOf(built));
  const doc::LaunchText written = doc::LaunchOf(std::get<model::Plan>(planned));
  GPS_CHECK(written.left_out.empty());
  const auto again = gst::ParseLaunch(written.text, 0);
  if (const auto* why = std::get_if<std::string>(&again)) {
    GPS_CHECK_EQ(written.text + "\n" + *why, lines);
  } else {
    GPS_CHECK_EQ(Lines(std::get<model::Imported>(again), true), lines);
  }
}

}  // namespace

int main(int argc, char** argv) {
  gst_init(&argc, &argv);
  std::vector<std::string> texts = {
      // a test picture, shown
      "gst-launch-1.0 videotestsrc ! videoconvert ! autovideosink",
      "videotestsrc pattern=ball num-buffers=100 ! "
      "video/x-raw,width=640,height=480,framerate=30/1 ! fakesink sync=false",
      "gst-launch-1.0 -v v4l2src device=/dev/video0 ! "
      "'image/jpeg, width=1280, height=720' ! jpegdec ! videoconvert ! "
      "autovideosink",
      // cameras: the pads come later
      "rtspsrc location=rtsp://10.0.0.5/door latency=100 ! rtph264depay ! "
      "h264parse ! avdec_h264 ! videoconvert ! autovideosink",
      "uridecodebin uri=file:///tmp/a.mp4 ! videoconvert ! autovideosink",
      "filesrc location=\"/tmp/my film.mp4\" ! qtdemux name=d "
      "d.video_0 ! queue ! h264parse ! avdec_h264 ! fakesink "
      "d.audio_0 ! queue ! aacparse ! avdec_aac ! fakesink",
      "filesrc location=/tmp/a.mp4 ! qtdemux ! h264parse ! avdec_h264 ! "
      "autovideosink",
      "filesrc location=/tmp/a.mkv ! matroskademux ! h264parse ! mp4mux ! "
      "filesink location=/tmp/a.mp4",
      // files out
      "gst-launch-1.0 -e videotestsrc num-buffers=300 ! x264enc "
      "tune=zerolatency bitrate=500 ! h264parse ! mp4mux name=mux ! "
      "filesink location=a.mp4 audiotestsrc num-buffers=500 ! avenc_aac ! "
      "aacparse ! mux.",
      "audiotestsrc wave=sine freq=440 ! audioconvert ! audioresample ! "
      "audio/x-raw,rate=48000,channels=2 ! opusenc ! oggmux ! "
      "filesink location=a.ogg",
      "videotestsrc ! x264enc ! mpegtsmux ! hlssink max-files=5",
      // branches
      "videotestsrc ! tee name=t ! queue ! autovideosink "
      "t. ! queue leaky=downstream max-size-buffers=1 ! x264enc ! flvmux ! "
      "rtmpsink location='rtmp://a.example/live/x live=1'",
      "videotestsrc ! tee name=t t.src_0 ! fakesink t.src_1 ! queue ! fakesink",
      // mixers
      "compositor name=mix sink_0::xpos=0 sink_1::xpos=320 "
      "sink_1::alpha=0.5 ! videoconvert ! autovideosink "
      "videotestsrc ! video/x-raw,width=320 ! mix.sink_0 "
      "videotestsrc pattern=snow ! video/x-raw,width=320 ! mix.sink_1",
      "audiotestsrc ! audiomixer name=m ! fakesink audiotestsrc freq=880 ! m.",
      "videotestsrc ! f. videotestsrc ! f. funnel name=f ! fakesink",
      "input-selector name=s ! fakesink videotestsrc ! s.sink_0 "
      "videotestsrc ! s.sink_1",
      // what lies on top follows the order in which the pads are asked for
      "videotestsrc ! tee name=t ! videoscale ! m. "
      "t. ! video/x-raw,width=640 ! m. "
      "videotestsrc pattern=ball ! timeoverlay ! m. compositor name=m ! "
      "fakesink",
      // two pads that are both to be asked for
      "videotestsrc ! tee ! funnel ! fakesink",
      // over the network
      "videotestsrc ! x264enc ! rtph264pay config-interval=1 pt=96 ! "
      "udpsink host=127.0.0.1 port=5000",
      "udpsrc port=5000 caps=\"application/x-rtp,media=video,"
      "encoding-name=H264,payload=96\" ! rtph264depay ! decodebin ! "
      "fakesink",
      "( videotestsrc ! x264enc ! rtph264pay name=pay0 pt=96 )",
      // words on the picture
      "videotestsrc ! timeoverlay halignment=right ! "
      "textoverlay text=\"it's 5 o'clock!\" ! fakesink",
      // DeepStream
      "nvurisrcbin uri=rtsp://10.0.0.5/door ! m.sink_0 "
      "nvurisrcbin uri=rtsp://10.0.0.6/door ! m.sink_1 "
      "nvstreammux name=m batch-size=2 width=1280 height=720 ! "
      "nvinfer config-file-path=/tmp/infer.txt ! nvtracker ! "
      "nvmultistreamtiler rows=1 columns=2 ! "
      "'video/x-raw(memory:NVMM),format=RGBA' ! nvdsosd ! nveglglessink",
      "nvstreamdemux name=d filesrc ! d. d.src_0 ! queue ! fakesink "
      "d.src_1 ! queue ! fakesink",
  };
  if (argc > 1) texts = {argv + 1, argv + argc};  // others, to try
  for (const std::string& text : texts) BothWays(text);
  return gps::testing::Finish("bothways_test");
}
