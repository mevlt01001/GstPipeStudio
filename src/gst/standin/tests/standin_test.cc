// standin_test.cc – while a pipeline is only looked at, no element of this
// GStreamer writes a file or sends anything, and the check still says what a
// run would. Elements that are not installed here are left out.
// SPDX-License-Identifier: MIT
#include "gst/standin/standin.h"

#include <sys/socket.h>
#include <unistd.h>

#include <cstdio>
#include <optional>
#include <string>
#include <vector>

#include <gst/gst.h>
#include <netinet/in.h>

#include "os/files/files.h"
#include "testing/check.h"

namespace {

using gps::gst::StandIns;
using gps::testing::Contains;

const char* const kPicture =
    "videotestsrc num-buffers=5 ! video/x-raw,width=64,height=48 ! ";
const char* const kJpeg = "videotestsrc num-buffers=5 ! jpegenc ! ";
const char* const kTs =
    "fakesrc num-buffers=5 sizetype=fixed sizemax=188 format=time "
    "do-timestamp=true ! video/mpegts,systemstream=true ! ";

struct Played {
  std::string end;  // "eos", or what went wrong
  std::vector<StandIns::Problem> problems;
};

// Plays the description to its end, as a check (stand_ins) or for real.
Played Play(const std::string& text, bool check = true) {
  Played out;
  StandIns stand_ins;
  GError* error = nullptr;
  GstElement* pipeline = gst_parse_launch(text.c_str(), &error);
  if (error != nullptr) {
    out.end = std::string("no pipeline: ") + error->message;
    g_clear_error(&error);
    if (pipeline != nullptr) gst_object_unref(pipeline);
    return out;
  }
  if (check) stand_ins.Watch(pipeline);
  gst_element_set_state(pipeline, GST_STATE_PLAYING);
  GstBus* bus = gst_element_get_bus(pipeline);
  GstMessage* last = gst_bus_timed_pop_filtered(
      bus, 10 * GST_SECOND,
      static_cast<GstMessageType>(GST_MESSAGE_ERROR | GST_MESSAGE_EOS));
  if (last == nullptr) {
    out.end = "no end";
  } else if (GST_MESSAGE_TYPE(last) == GST_MESSAGE_EOS) {
    out.end = "eos";
  } else {
    gst_message_parse_error(last, &error, nullptr);
    out.end = error->message;
    g_clear_error(&error);
  }
  if (last != nullptr) gst_message_unref(last);
  gst_element_set_state(pipeline, GST_STATE_NULL);
  gst_object_unref(bus);
  gst_object_unref(pipeline);
  out.problems = stand_ins.Problems();
  return out;
}

bool Installed(const std::string& factory) {
  GstElementFactory* found = gst_element_factory_find(factory.c_str());
  if (found != nullptr) gst_object_unref(found);
  if (found == nullptr) std::printf("   (no %s here)\n", factory.c_str());
  return found != nullptr;
}

// A port of this computer that listens, and whether anything came to it.
class Listener {
 public:
  explicit Listener(int type)
      : type_(type), fd_(socket(AF_INET, type | SOCK_NONBLOCK, 0)) {
    sockaddr_in at{};
    at.sin_family = AF_INET;
    at.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t size = sizeof at;
    GPS_CHECK(bind(fd_, reinterpret_cast<sockaddr*>(&at), size) == 0);
    if (type_ == SOCK_STREAM) GPS_CHECK(listen(fd_, 8) == 0);
    GPS_CHECK(getsockname(fd_, reinterpret_cast<sockaddr*>(&at), &size) == 0);
    port = std::to_string(ntohs(at.sin_port));
  }
  Listener(const Listener&) = delete;
  Listener& operator=(const Listener&) = delete;
  ~Listener() { close(fd_); }

  bool Heard() {
    char byte = 0;
    const auto got = type_ == SOCK_STREAM ? accept(fd_, nullptr, nullptr)
                                          : recv(fd_, &byte, 1, 0);
    if (type_ == SOCK_STREAM && got >= 0) close(static_cast<int>(got));
    return got >= 0;
  }

  std::string port;

 private:
  int type_, fd_;
};

// A file someone has, under every name a sink here could write.
void FilesStay() {
  std::puts("-- files stay as they are");
  const gps::os::TempFolder folder("gps-standin");
  const std::string in = folder.path() + "/", bytes = "someone's film";
  const struct {
    const char* sink;
    std::string text, file;
  } cases[] = {
      {"filesink", kPicture + ("filesink location=" + in + "film"), "film"},
      {"filesink",
       kJpeg + ("qtmux moov-recovery-file=" + in +
                "rescue ! filesink "
                "location=" +
                in + "film"),
       "rescue"},
      {"multifilesink", kPicture + ("multifilesink location=" + in + "film%d"),
       "film0"},
      {"curlfilesink",
       kPicture + ("curlfilesink location=file://" + in + " file-name=film"),
       "film"},
      {"videocodectestsink",
       kPicture + ("videocodectestsink location=" + in + "film"), "film"},
      {"splitmuxsink",
       kJpeg + ("splitmuxsink muxer-factory=qtmux location=" + in + "film%d"),
       "film0"},
      {"hlssink",
       kTs + ("hlssink location=" + in + "piece%d playlist-location=" + in +
              "film"),
       "film"},
      {"vp8enc",
       kPicture + ("vp8enc multipass-mode=first-pass multipass-cache-file=" +
                   in + "film ! fakesink"),
       "film"},
  };
  for (const auto& c : cases) {
    if (!Installed(c.sink)) continue;
    std::printf("   %s\n", c.sink);
    GPS_CHECK(!gps::os::WriteFileAtomic(in + c.file, bytes));
    const Played checked = Play(c.text);
    GPS_CHECK_EQ(checked.end, "eos");
    GPS_CHECK_EQ(checked.problems.size(), size_t{0});
    GPS_CHECK(gps::os::ReadFile(in + c.file) == bytes);
    GPS_CHECK_EQ(gps::os::FilesIn(folder.path(), "").size(), size_t{1});
    Play(c.text, false);  // the same for real: this is the file it writes
    GPS_CHECK(gps::os::ReadFile(in + c.file) != bytes);
    for (const std::string& f : gps::os::FilesIn(folder.path(), "")) {
      gps::os::Remove(f);
    }
  }
}

// What sends, to a port that listens: nobody calls.
void NothingIsSent() {
  std::puts("-- nothing is sent");
  Listener tcp(SOCK_STREAM), udp(SOCK_DGRAM);
  const std::string flv = "fakesrc num-buffers=3 ! video/x-flv ! ",
                    at = "127.0.0.1:" + tcp.port,
                    tcp_port = " host=127.0.0.1 port=" + tcp.port;
  const struct {
    const char* sink;
    std::string text;
  } cases[] = {
      {"udpsink", kPicture + ("udpsink host=127.0.0.1 port=" + udp.port)},
      {"dynudpsink", kPicture + std::string("dynudpsink")},
      {"multiudpsink",
       kPicture + ("multiudpsink clients=127.0.0.1:" + udp.port)},
      {"rtpsink",
       kJpeg + ("rtpjpegpay ! rtpsink uri=rtp://127.0.0.1:" + udp.port)},
      {"srtsink", kPicture + ("srtsink uri=srt://127.0.0.1:" + udp.port)},
      {"tcpclientsink", kPicture + ("tcpclientsink" + tcp_port)},
      {"tcpserversink",
       kPicture + std::string("tcpserversink host=127.0.0.1 port=0")},
      {"souphttpclientsink",
       kPicture + ("souphttpclientsink location=http://" + at + "/x")},
      {"curlhttpsink",
       kPicture + ("curlhttpsink location=http://" + at + "/x")},
      {"curlftpsink", kPicture + ("curlftpsink location=ftp://" + at + "/x")},
      {"rtmpsink", flv + "rtmpsink location=rtmp://" + at + "/live/x"},
      {"rtmp2sink", flv + "rtmp2sink location=rtmp://" + at + "/live/x"},
      {"rtspclientsink",
       kJpeg + ("rtspclientsink location=rtsp://" + at + "/x")},
      {"multifdsink", kPicture + std::string("multifdsink")},
      {"shmsink", kPicture + std::string("shmsink socket-path=./gps-shm")},
      {"fdsink", kPicture + std::string("fdsink fd=1")},
  };
  for (const auto& c : cases) {
    if (!Installed(c.sink)) continue;
    std::printf("   %s\n", c.sink);
    const Played checked = Play(c.text);
    GPS_CHECK_EQ(checked.end, "eos");
    GPS_CHECK_EQ(checked.problems.size(), size_t{0});
    GPS_CHECK(!tcp.Heard() && !udp.Heard());
    GPS_CHECK(!gps::os::Exists("./gps-shm"));
  }
  // The same for real: these ports do hear.
  Play(cases[0].text, false);
  GPS_CHECK(udp.Heard());
  Play(cases[5].text, false);
  GPS_CHECK(tcp.Heard());
}

// What a source sends to its camera asks for the pictures: it stays what it is.
void ACameraIsAnswered() {
  std::puts("-- a camera's source may answer it");
  if (!Installed("rtpsrc")) return;
  StandIns stand_ins;
  GstElement* pipeline =
      gst_parse_launch("rtpsrc ! fakesink udpsink name=mine", nullptr);
  stand_ins.Watch(pipeline);
  int answers = 0;
  GstIterator* all = gst_bin_iterate_recurse(GST_BIN(pipeline));
  GValue item = G_VALUE_INIT;
  while (gst_iterator_next(all, &item) == GST_ITERATOR_OK) {
    const std::string type = G_OBJECT_TYPE_NAME(g_value_get_object(&item));
    answers += type == "GstDynUDPSink" ? 1 : 0;
    GPS_CHECK(type != "GstUDPSink");  // the pipeline's own sender
    g_value_reset(&item);
  }
  GPS_CHECK_EQ(answers, 1);
  g_value_unset(&item);
  gst_iterator_free(all);
  gst_object_unref(pipeline);
}

std::string Said(const std::string& text) {
  std::string all;
  for (const auto& p : Play(text).problems) {
    all += (all.empty() ? "" : "; ") + p.element + "|" + p.message;
  }
  return all;
}

void SaysWhatARunWould() {
  std::puts("-- what a run would stop at");
  const gps::os::TempFolder folder("gps-standin");
  const std::string in = folder.path();
  GPS_CHECK_EQ(Said(kPicture + std::string("filesink name=f")),
               "f|f has no file: set its location");
  GPS_CHECK_EQ(Said(kPicture + ("filesink name=f location=" + in + "/no/x")),
               "f|f: there is no folder " + in + "/no");
  GPS_CHECK_EQ(Said(kPicture + ("filesink name=f location=" + in)),
               "f|f: " + in + " is a folder: name a file in it");
  GPS_CHECK_EQ(
      Said(kPicture + ("multifilesink name=f location=" + in + "/no/x%d")),
      "f|f: there is no folder " + in + "/no");
  GPS_CHECK_EQ(
      Said(kPicture + ("multifilesink name=f location=" + in + "/%d/x")), "");
  GPS_CHECK_EQ(
      Said(kJpeg + std::string("splitmuxsink name=s muxer-factory=qtmux")),
      "s|s has no file: set its location");
  GPS_CHECK_EQ(Said(kJpeg + std::string("splitmuxsink name=s "
                                        "muxer-factory=qtmux sink=fakesink")),
               "");
  GPS_CHECK_EQ(
      Said(kJpeg + ("splitmuxsink name=s muxer-factory=qtmux location=" + in +
                    "/no/x%d.mov")),
      "s|s: there is no folder " + in + "/no");
  GPS_CHECK_EQ(Said(kTs + ("hlssink name=h location=" + in +
                           "/x%d playlist-location=" + in + "/no/y")),
               "h|h: there is no folder " + in + "/no");
  GPS_CHECK_EQ(Said(kPicture +
                    ("( name=mine filesink name=f location=" + in + "/no/x )")),
               "mine|mine: f: there is no folder " + in + "/no");
  if (Installed("rtspclientsink")) {
    GPS_CHECK_EQ(Said(kJpeg + std::string("rtspclientsink name=r")),
                 "r|r has no address: set its location");
  }
  if (geteuid() != 0) {  // root may write anywhere
    GPS_CHECK_EQ(Said(kPicture + std::string("filesink name=f location=/x")),
                 "f|f: /x cannot be written");
  }
}

// ---- a sender that is neither a GstBaseSink nor a bin

int g_sent = 0;

GstFlowReturn Send(GstPad*, GstObject*, GstBuffer* buffer) {
  ++g_sent;
  gst_buffer_unref(buffer);
  return GST_FLOW_OK;
}

void SenderClass(gpointer klass, gpointer) {
  auto* element = GST_ELEMENT_CLASS(klass);
  gst_element_class_set_static_metadata(element, "Sender", "Sink/Network",
                                        "Sends", "Test");
  gst_element_class_add_pad_template(
      element, gst_pad_template_new("sink", GST_PAD_SINK, GST_PAD_ALWAYS,
                                    gst_caps_new_any()));
}

void SenderInit(GTypeInstance* self, gpointer klass) {
  GstPad* pad = gst_pad_new_from_template(
      gst_element_class_get_pad_template(GST_ELEMENT_CLASS(klass), "sink"),
      "sink");
  gst_pad_set_chain_function(pad, &Send);
  gst_element_add_pad(GST_ELEMENT(self), pad);
}

void AnyElement() {
  std::puts("-- an element of a kind of its own");
  GTypeInfo info{};
  info.class_size = sizeof(GstElementClass);
  info.class_init = &SenderClass;
  info.instance_size = sizeof(GstElement);
  info.instance_init = &SenderInit;
  gst_element_register(
      nullptr, "gpssender", GST_RANK_NONE,
      g_type_register_static(GST_TYPE_ELEMENT, "GpsSender", &info,
                             static_cast<GTypeFlags>(0)));
  const std::string text =
      kPicture + std::string("tee name=t ! fakesink t. ! gpssender");
  GPS_CHECK_EQ(Play(text).end, "eos");
  GPS_CHECK_EQ(g_sent, 0);
  Play(text, false);
  GPS_CHECK_EQ(g_sent, 5);
}

}  // namespace

int main(int argc, char** argv) {
  gst_init(&argc, &argv);
  FilesStay();
  NothingIsSent();
  ACameraIsAnswered();
  SaysWhatARunWould();
  AnyElement();
  return gps::testing::Finish("standin_test");
}
