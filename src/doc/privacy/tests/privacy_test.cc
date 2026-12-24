// privacy_test.cc – what is private is taken out and told; the rest is left as
// it is.
// SPDX-License-Identifier: MIT
#include "doc/privacy/privacy.h"

#include <cstdio>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "model/graph/graph.h"
#include "testing/check.h"

namespace {

using gps::model::Graph;

struct Case {
  std::string factory, property, value, left, told;
};

// The value of a pipeline's one property, and what was told of it.
void Check(const Case& c) {
  Graph g;
  g.Add(Graph::Element{"e", c.factory, "", {{c.property, c.value}}, {}, {}});
  const gps::doc::Shareable out = gps::doc::WithoutPrivate(g, "/data/ana");
  GPS_CHECK_EQ(out.graph.elements()[0].props.at(c.property), c.left);
  std::string told;
  for (const std::string& t : out.taken_out) {
    told += (told.empty() ? "" : "; ") + t;
  }
  GPS_CHECK_EQ(told, c.told);
}

}  // namespace

int main() {
  std::puts("-- who one is in an address");
  const std::string k_login = "the user name and password in e's location";
  Check({"rtspsrc", "location", "rtsp://ana:12@34@10.0.0.5:554/door?ch=1",
         "rtsp://10.0.0.5:554/door?ch=1", k_login});
  Check({"rtspsrc", "location", "rtsp://ana:p/w@10.0.0.5/door",
         "rtsp://10.0.0.5/door", k_login});
  Check({"souphttpsrc", "location", "http://ana@host", "http://host",
         "the user name in e's location"});
  Check({"webrtcbin", "turn-server", "turn://ana:x@turn.example.com:3478",
         "turn://turn.example.com:3478",
         "the user name and password in e's turn-server"});

  std::puts("-- a stream's key, a token in an address");
  Check({"rtmpsink", "location", "rtmp://a.example.com/live2/ab-cd live=1",
         "rtmp://a.example.com/live2/<key> live=1",
         "the stream's key in e's location"});
  Check({"rtmp2sink", "stream", "ab-cd", "<key>", "e's stream"});
  Check({"souphttpsrc", "location", "https://h/a.m3u8?x=1&token=abc&y=2",
         "https://h/a.m3u8?x=1&token=<hidden>&y=2",
         "the token in e's location"});
  Check({"srtsink", "uri", "srt://h:7001?passphrase=0123456789&mode=caller",
         "srt://h:7001?passphrase=<hidden>&mode=caller",
         "the passphrase in e's uri"});
  Check({"nvmsgbroker", "conn-str", "HostName=h;SharedAccessKey=ab=",
         "HostName=h;SharedAccessKey=<hidden>",
         "the SharedAccessKey in e's conn-str"});

  std::puts("-- a secret by its name");
  for (const char* name :
       {"password", "user-pw", "proxy-passwd", "user-id", "secret-access-key",
        "encoder-key", "secure-token", "cookies", "ssh-key-passphrase"}) {
    Check({"x", name, "v", "<hidden>", "e's " + std::string(name)});
  }
  Check({"souphttpsrc", "extra-headers",
         "h, Authorization=(string)\"Bearer a b\";",
         "h, Authorization=<hidden>",
         "the Authorization in e's extra-headers"});

  std::puts("-- a path under a home folder");
  Check({"filesink", "location", "/home/ana/my videos/door 1.mp4", "door 1.mp4",
         "the folder in e's location"});
  Check({"filesrc", "location", "/data/ana/x/%05d.jpg", "%05d.jpg",
         "the folder in e's location"});
  Check({"uridecodebin", "uri", "file:///Users/ana/a.mp4", "file:///a.mp4",
         "the folder in e's uri"});
  Check({"x", "models", "/home/ana/a.onnx;/home/ana/b/", "a.onnx;b",
         "the folder in e's models; the folder in e's models"});
  Check({"x", "command", "play /home/ana/a.mp4 now", "play a.mp4 now",
         "the folder in e's command"});
  Check({"x", "folder", "/home/ana", "~", "the folder in e's folder"});

  std::puts("-- nothing private: left alone, and nothing told");
  for (const auto& [name, value] :
       std::vector<std::pair<const char*, const char*>>{
           {"location", "rtsp://10.0.0.5:554/door@2"},
           {"location", "https://example.com/home/live/@me/a.m3u8"},
           {"location", "rtmp://localhost/live"},
           {"location", "/mnt/disk/home/ana/a.mp4"},
           {"location", "/data/anabel/a.mp4"},
           {"key-int-max", "60"},
           {"token-partitions", "2"},
           {"pass", "cbr"},
           {"rtp-auth", "hmac-sha1-80"},
           {"random-key", "true"},
           {"user-agent", "Mozilla/5.0"},
           {"option-string", "keyint=60:pass=1"},
           {"caps", "video/x-raw, width=640"},
       }) {
    Check({"x", name, value, value, ""});
  }

  std::puts("-- a template's parameters and a pad's properties too");
  Graph g;
  g.Add(Graph::Template{
      "cam", {{"template", "door"}, {"prop.url", "rtsp://a:b@h/x"}}});
  g.Add(
      Graph::Link{{"cam", "src", -1}, {"mix", "sink_%u"}, "", {{"key", "k"}}});
  const gps::doc::Shareable out = gps::doc::WithoutPrivate(g);
  GPS_CHECK_EQ(*out.graph.templates()[0].Get("prop.url"), "rtsp://h/x");
  GPS_CHECK_EQ(out.graph.links()[0].sink_pad_props.at("key"), "<hidden>");
  GPS_CHECK_EQ(out.taken_out.size(), 2U);

  std::puts("-- any text: a log's line");
  GPS_CHECK_EQ(
      gps::doc::WithoutSecrets("open rtsp://a:b@h/x and rtmp://h/live/k "
                               "failed: user-pw=\"a b\" at 3"),
      "open rtsp://h/x and rtmp://h/live/<key> failed: user-pw=<hidden> at 3");
  return gps::testing::Finish("privacy_test");
}
