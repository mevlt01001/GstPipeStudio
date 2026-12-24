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

  std::puts("-- whatever characters the password has");
  for (const char* who :
       {"admin:1234#", "admin:12/34", "admin:1234/5", "admin:pa?ss",
        "admin:12?34", "admin:pa ss", "admin:12 34", "admin:pa'ss",
        "admin:12\"3", "admin:a@b:c", "admin:<b>&c=d", "admin:a://b",
        "admin: 12", "admin:'12", "admin:p@5<",
        "admin:", "ana@example.com:1234/5", "1700:ana:ab/cd="}) {
    const std::string login = std::string("rtsp://") + who + "@10.0.0.5/ch1";
    Graph g;
    g.Add(Graph::Element{"e", "rtspsrc", "", {{"location", login}}, {}, {}});
    const gps::doc::Shareable out = gps::doc::WithoutPrivate(g);
    GPS_CHECK_EQ(out.graph.elements()[0].props.at("location"),
                 "rtsp://10.0.0.5/ch1");
    GPS_CHECK(!out.taken_out.empty() && out.taken_out.back() == k_login);
    GPS_CHECK_EQ(gps::doc::WithoutSecrets(login), "rtsp://10.0.0.5/ch1");
  }
  Check({"rtspsrc", "location", "rtsp://admin:1234/5@cam:554/ch1",
         "rtsp://cam:554/ch1", k_login});
  Check({"nvmultiurisrcbin", "uri-list",
         "rtsp://10.0.0.4/a,rtsp://a:b@10.0.0.5/b,rtsp://a:1/2@10.0.0.6/c",
         "rtsp://10.0.0.4/a,rtsp://10.0.0.5/b,rtsp://10.0.0.6/c",
         "the user name and password in e's uri-list; the user name and "
         "password in e's uri-list"});
  Check({"souphttpsrc", "proxy", "ana:p=w@proxy:3128", "proxy:3128",
         "the user name and password in e's proxy"});

  std::puts("-- what cameras, recorders and services put into an address");
  const auto address = [](const std::string& value, const std::string& left,
                          const std::string& told) {
    Check({"e", "location", value, left, told});
  };
  const std::string cam = "http://10.0.0.5/";
  address(cam + "a.cgi?usr=ana&pwd=x&resolution=32",
          cam + "a.cgi?usr=<hidden>&pwd=<hidden>&resolution=32",
          "the usr in e's location; the pwd in e's location");
  address(cam + "a.cgi?loginuse=ana&loginpas=x,y;z'q",
          cam + "a.cgi?loginuse=<hidden>&loginpas=<hidden>",
          "the loginuse in e's location; the loginpas in e's location");
  for (const char* name : {"psw", "pass", "PWD", "auth", "account", "apikey",
                           "accesstoken", "SessionToken", "X-Amz-Signature",
                           "X-Amz-Credential", "sig", "txSecret", "auth_key",
                           "wowzatokenhash", "hmac", "_sid", "md5", "cid"}) {
    address(cam + "x?channel=1&" + name + "=a%2Fb==&subtype=0",
            cam + "x?channel=1&" + name + "=<hidden>&subtype=0",
            std::string("the ") + name + " in e's location");
  }
  address("rtsp://10.0.0.5:554/user=ana&password=x&channel=1&stream=0.sdp?",
          "rtsp://10.0.0.5:554/user=<hidden>&password=<hidden>&channel=1"
          "&stream=0.sdp?",
          "the user in e's location; the password in e's location");
  address("rtsp://10.0.0.5:554/user=ana_password=x_channel=1_stream=0.sdp",
          "rtsp://10.0.0.5:554/user=<hidden>", "the user in e's location");
  address(cam + "api/stream.mp4?src=rtsp%3A%2F%2Fana%3Ax%4010.0.0.6%2Fa&w=1",
          cam + "api/stream.mp4?src=<hidden>&w=1", "the src in e's location");
  address("rtsps://10.0.0.5:7441/N9sQkXw2ZbT4rLmV?enableSrtp",
          "rtsps://10.0.0.5:7441/<key>?enableSrtp", "the key in e's location");
  address("rtmps://a.example.com:443/rtmp/FB-1-0-Abc?s_bl=1&a=AbyT&token=x",
          "rtmps://a.example.com:443/rtmp/<key>",
          "the stream's key in e's location; the token in e's location");
  address("rtmp://h/app playpath=ab-cd pubUser=ana pubPasswd=x live=1",
          "rtmp://h/app playpath=<hidden> pubUser=<hidden> "
          "pubPasswd=<hidden> live=1",
          "the playpath in e's location; the pubUser in e's location; the "
          "pubPasswd in e's location");
  address("srt://h:7001?mode=caller&streamid=#!::r=door,u=ana,s=x&latency=9",
          "srt://h:7001?mode=caller&streamid=<hidden>&latency=9",
          "the streamid in e's location");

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
  Check({"nvmsgbroker", "conn-str", "10.0.0.5;5672;ana;x",
         "10.0.0.5;5672;<hidden>", "what follows the port in e's conn-str"});

  std::puts("-- a secret by its name");
  for (const char* name :
       {"password", "user-pw", "proxy-passwd", "user-id", "secret-access-key",
        "encoder-key", "secure-token", "cookies", "ssh-key-passphrase",
        "streamid", "api-key", "auth-token", "pem", "mail-from",
        "signaller::auth-token"}) {
    Check({"x", name, "v", "<hidden>", "e's " + std::string(name)});
  }
  Check({"souphttpsrc", "extra-headers",
         "h, Authorization=(string)\"Bearer a b\";",
         "h, Authorization=<hidden>;",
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
           {"location", "https://example.com/npm/player@1.2.3/a.mp4"},
           {"location", "rtsp://[::1]:8554/cam@2"},
           {"location", "rtsp://10.0.0.5/cam/realmonitor?channel=1&subtype=0"},
           {"location", "rtsp://10.0.0.5:554/Streaming/Channels/101"},
           {"location", "https://example.com/f08e80da-bf1d-4e3d-8899-f0f6155f"},
           {"location", "srt://:7001?mode=listener&latency=200&pbkeylen=16"},
           {"location", "rtmp://localhost/live"},
           {"location", "/mnt/disk/a:b@c.mp4"},
           {"conn-str", "10.0.0.5;9092"},
           {"text", "Basic settings: on"},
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
  g.Add(Graph::Link{{"cam", "src", -1},
                    {"mix", "sink_%u"},
                    "application/x-srtp, srtp-key=(buffer)0123, ssrc=(uint)1",
                    {{"key", "k"}}});
  const gps::doc::Shareable out = gps::doc::WithoutPrivate(g);
  GPS_CHECK_EQ(*out.graph.templates()[0].Get("prop.url"), "rtsp://h/x");
  GPS_CHECK_EQ(out.graph.links()[0].sink_pad_props.at("key"), "<hidden>");
  GPS_CHECK_EQ(out.graph.links()[0].caps,
               "application/x-srtp, srtp-key=<hidden>, ssrc=(uint)1");
  GPS_CHECK_EQ(out.taken_out.size(), 3U);
  // A shared pipeline that is shared again has nothing private left.
  GPS_CHECK(gps::doc::WithoutPrivate(out.graph).taken_out.empty());

  std::puts("-- any text: a log's line");
  GPS_CHECK_EQ(
      gps::doc::WithoutSecrets("open rtsp://a:b@h/x and rtmp://h/live/k "
                               "failed: user-pw=\"a b\" at 3"),
      "open rtsp://h/x and rtmp://h/live/<key> failed: user-pw=<hidden> at 3");
  const struct {
    std::string line, left;
  } lines[] = {
      {R"({"location":"x","user-pw":"s \"3","n":1})",
       R"({"location":"x","user-pw":<hidden>,"n":1})"},
      {R"("{\"user-pw\":\"s3\",\"n\":1}")",
       R"("{\"user-pw\":<hidden>,\"n\":1}")"},
      {R"({"op":"set_property","property":"user-pw","value":"s3"})",
       R"({"op":"set_property","property":"user-pw","value":<hidden>})"},
      {R"({"value":"s3","property":"cookies"},{"value":"a","property":"b"})",
       R"({"value":<hidden>,"property":"cookies"},{"value":"a","property":"b"})"},
      {R"("cookies":["a=1","b=2"], "user-id":null)",
       R"("cookies":<hidden>, "user-id":null)"},
      {"caps passphrase: s3cretpw", "caps passphrase: <hidden>"},
      {"password: ab,cd;ef&g, then", "password: <hidden> then"},
      {"/GstPipeline:p/GstSoupHTTPSrc:src: user-pw = s3",
       "/GstPipeline:p/GstSoupHTTPSrc:src: user-pw = <hidden>"},
      {"with Bearer abc.def-1, or Basic YTpi",
       "with Bearer <hidden>, or Basic <hidden>"},
      {"Proxy-Authorization: Digest username=\"a\", response=\"b\"",
       "Proxy-Authorization: <hidden>"},
      {"Cookie: a=1; b=2\nHost: h", "Cookie: <hidden>\nHost: h"},
      {"location=\"rtsp://a:b@h/x\" latency=0",
       "location=\"rtsp://h/x\" latency=0"},
      {"proxy=ana:x@proxy.example.com:3128 is off",
       "proxy=proxy.example.com:3128 is off"},
      {"rtsp://10.0.0.5:554: refused, ask ana@example.com",
       "rtsp://10.0.0.5:554: refused, ask example.com"},
      {"gst_pad_push:<src@0x55d0> basic settings, key-frame: 3",
       "gst_pad_push:<src@0x55d0> basic settings, key-frame: 3"},
  };
  for (const auto& l : lines) {
    GPS_CHECK_EQ(gps::doc::WithoutSecrets(l.line), l.left);
  }
  return gps::testing::Finish("privacy_test");
}
