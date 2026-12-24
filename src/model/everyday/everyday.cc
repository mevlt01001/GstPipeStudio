// everyday.cc – see everyday.h.
// SPDX-License-Identifier: MIT
#include "model/everyday/everyday.h"

#include <algorithm>
#include <limits>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "model/catalog/catalog.h"

namespace gps::model {
namespace {

constexpr Everyday kBegin[] = {
    {"videotestsrc", "A test picture", "pattern bars ball dummy example"},
    {"v4l2src", "A camera on this computer", "webcam usb capture card"},
    {"rtspsrc", "A network camera", "ip cctv surveillance stream"},
    {"filesrc", "A file", "open read load video movie mp4 mkv"},
    {"uridecodebin", "Any file or address, opened",
     "url http play video movie mp4 stream"},
    {"ximagesrc", "What is on this screen",
     "desktop capture record screencast"},
    {"udpsrc", "What another computer sends", "network receive stream"},
    {"srtsrc", "What another computer sends, over SRT", "network receive"},
    {"souphttpsrc", "A file from the web", "http https url download"},
    {"appsrc", "Pictures from your own program", "code application push"},
};
constexpr Everyday kPicture[] = {
    {"videoconvert", "Another colour format", "rgb yuv nv12 i420 convert"},
    {"videoscale", "Another size", "resize width height bigger smaller"},
    {"videorate", "More or fewer pictures a second", "fps framerate slow"},
    {"capsfilter", "Asks for a format, a size or a rate",
     "caps width height format fps"},
    {"videocrop", "Cuts the edges off", "crop trim"},
    {"videobox", "Borders around it", "border padding letterbox"},
    {"videoflip", "Turns or mirrors it", "rotate mirror upside down"},
    {"videobalance", "Brightness, contrast, colours", "dark light saturation"},
    {"textoverlay", "Text on the picture", "title caption subtitle write"},
    {"clockoverlay", "The time of day on the picture", "clock timestamp date"},
    {"timeoverlay", "How long it has played, on the picture", "timer stamp"},
    {"deinterlace", "Smooth pictures from an old camera or TV", "interlaced"},
};
constexpr Everyday kCompress[] = {
    {"decodebin", "Opens what comes in, whatever it is",
     "decode decoder unpack mp4 h264"},
    {"x264enc", "Compresses to H.264", "encode encoder avc h264"},
    {"nvh264enc", "Compresses to H.264 on an NVIDIA card",
     "encode encoder gpu nvenc hardware"},
    {"vaapih264enc", "Compresses to H.264 on an Intel or AMD chip",
     "encode encoder gpu hardware"},
    {"h264parse", "Reads H.264 for what comes next", "parse avc"},
    {"avdec_h264", "Opens H.264", "decode decoder avc"},
    {"nvh264dec", "Opens H.264 on an NVIDIA card",
     "decode decoder gpu nvdec hardware"},
    {"x265enc", "Compresses to H.265, smaller than H.264",
     "encode encoder hevc h265"},
    {"h265parse", "Reads H.265 for what comes next", "parse hevc"},
    {"avdec_h265", "Opens H.265", "decode decoder hevc"},
    {"jpegenc", "Each picture as a JPEG", "encode photo snapshot mjpeg"},
    {"jpegdec", "Opens JPEG pictures", "decode photo mjpeg webcam"},
    {"pngenc", "Each picture as a PNG", "encode photo snapshot"},
};
constexpr Everyday kSplit[] = {
    {"queue", "Lets what follows work at its own pace",
     "buffer thread parallel faster"},
    {"tee", "One stream to several places", "split copy branch fork both"},
    {"compositor", "Several pictures as one",
     "mix side by side grid overlay picture in picture mosaic"},
    {"mp4mux", "Picture and sound into an MP4 file", "mux container record"},
    {"matroskamux", "Picture and sound into an MKV file",
     "mux container record"},
    {"mpegtsmux", "Picture and sound into one stream (MPEG-TS)",
     "mux container ts"},
    {"flvmux", "Picture and sound for a live stream (RTMP)",
     "mux container youtube twitch"},
    {"qtdemux", "An MP4 file, taken apart", "demux container mov"},
    {"matroskademux", "An MKV or WebM file, taken apart", "demux container"},
    {"input-selector", "One of several inputs, by choice", "switch change"},
};
constexpr Everyday kFind[] = {
    {"nvstreammux", "Several streams as one batch", "deepstream batch mux"},
    {"nvinfer", "Finds objects with a model",
     "ai detect detection yolo classify people cars inference"},
    {"nvtracker", "Follows them from picture to picture",
     "ai track tracking id"},
    {"nvdsanalytics", "Counts, and watches lines and areas",
     "ai count crossing zone"},
    {"nvdsosd", "Draws the boxes and names", "ai overlay bounding box"},
    {"nvmultistreamtiler", "All streams side by side", "grid mosaic tiles"},
    {"nvstreamdemux", "The batch, back to single streams", "split demux"},
    {"nvvideoconvert", "Another format or size, on the graphics card",
     "resize scale rgb nv12 gpu"},
    {"nvurisrcbin", "Any file or camera, opened on the graphics card",
     "source rtsp url gpu"},
    {"nvmultiurisrcbin", "Several files or cameras as one batch",
     "source rtsp url gpu"},
    {"nvv4l2decoder", "Opens video on the graphics card",
     "decode h264 h265 gpu hardware"},
    {"nvv4l2h264enc", "Compresses to H.264 on the graphics card",
     "encode gpu hardware"},
    {"nvmsgconv", "What was found, as a message", "json metadata"},
    {"nvmsgbroker", "Sends the messages on", "kafka mqtt amqp redis"},
};
constexpr Everyday kSound[] = {
    {"autoaudiosrc", "The microphone", "sound record mic voice"},
    {"audiotestsrc", "A test tone", "sound beep sine"},
    {"audioconvert", "Another sound format", "channels mono stereo"},
    {"audioresample", "Another sample rate", "sound 44100 48000 khz"},
    {"volume", "Louder or quieter", "sound mute gain"},
    {"audiomixer", "Several sounds as one", "mix"},
    {"level", "Tells how loud it is", "sound meter vu"},
    {"voaacenc", "Compresses sound to AAC", "encode encoder mp4"},
    {"avenc_aac", "Compresses sound to AAC", "encode encoder mp4"},
    {"opusenc", "Compresses sound to Opus", "encode encoder voice"},
    {"autoaudiosink", "The speakers", "sound play headphones"},
};
constexpr Everyday kNetwork[] = {
    {"rtph264pay", "Packs H.264 for the network", "rtp send stream"},
    {"rtph264depay", "Unpacks H.264 from the network", "rtp receive stream"},
    {"rtpjitterbuffer", "Puts what the network mixed up in order",
     "rtp delay latency"},
    {"rtmpsink", "A live stream: YouTube, Twitch",
     "rtmp broadcast send facebook"},
    {"srtsink", "Another computer, over SRT", "send stream"},
    {"rtspclientsink", "An RTSP server", "send stream publish"},
    {"tcpserversink", "Whoever connects, over TCP", "send stream server"},
    {"hlssink2", "A web page's player (HLS)", "http live m3u8 stream"},
    {"webrtcbin", "A web browser, both ways", "webrtc call"},
};
constexpr Everyday kEnd[] = {
    {"autovideosink", "A window on the screen", "show display play view see"},
    {"filesink", "A file", "save write record store mp4"},
    {"splitmuxsink", "Files of a chosen length", "save record parts minutes"},
    {"multifilesink", "Each picture a file of its own", "save jpg png frames"},
    {"udpsink", "Another computer", "network send stream"},
    {"appsink", "Your own program", "code application pull opencv"},
    {"fpsdisplaysink", "A window that tells the pictures a second",
     "show fps measure speed"},
    {"v4l2sink", "A camera that other programs see", "virtual webcam loopback"},
    {"fakesink", "Nowhere: to try things out", "nothing null discard test"},
};

constexpr EverydayGroup kGroups[] = {
    {"Where it begins", kBegin},
    {"Change the picture", kPicture},
    {"Compress and open", kCompress},
    {"Split and join", kSplit},
    {"Find things (NVIDIA DeepStream)", kFind},
    {"Sound", kSound},
    {"Network", kNetwork},
    {"Where it ends", kEnd},
};

struct Known {
  const Everyday* element;
  int place;  // among them all
};

const std::map<std::string_view, Known>& ByName() {
  static const auto kByName = [] {
    std::map<std::string_view, Known> all;
    int place = 0;
    for (const EverydayGroup& group : kGroups) {
      for (const Everyday& e : group.elements) {
        all.emplace(e.factory, Known{&e, place++});
      }
    }
    return all;
  }();
  return kByName;
}

}  // namespace

std::span<const EverydayGroup> EverydayGroups() { return kGroups; }

const Everyday* EverydayOf(std::string_view factory) {
  const auto it = ByName().find(factory);
  return it == ByName().end() ? nullptr : it->second.element;
}

std::vector<InstalledGroup> EverydayAmong(
    const std::vector<FactoryEntry>& installed) {
  std::map<std::string_view, const FactoryEntry*> there;
  for (const FactoryEntry& f : installed) there.emplace(f.factory, &f);
  std::vector<InstalledGroup> out;
  for (const EverydayGroup& group : kGroups) {
    InstalledGroup found{group.title, {}};
    for (const Everyday& e : group.elements) {
      const auto it = there.find(e.factory);
      if (it != there.end()) found.factories.push_back(it->second);
    }
    if (!found.factories.empty()) out.push_back(std::move(found));
  }
  return out;
}

void EverydayFirst(std::vector<std::string>& factories) {
  std::ranges::stable_sort(factories, {}, [](const std::string& name) {
    const auto it = ByName().find(name);
    return it == ByName().end() ? std::numeric_limits<int>::max()
                                : it->second.place;
  });
}

std::string WhatItDoes(const FactoryEntry& factory) {
  if (const Everyday* e = EverydayOf(factory.factory)) {
    return std::string(e->words);
  }
  return factory.long_name.empty() ? factory.klass : factory.long_name;
}

}  // namespace gps::model
