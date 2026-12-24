// sharelink_test.cc – what goes into a link comes out of it, a damaged one is
// told, and one that was sent long ago still opens.
// SPDX-License-Identifier: MIT
#include "doc/sharelink/sharelink.h"

#include <cstddef>
#include <cstdio>
#include <string>
#include <variant>

#include "doc/conffile/conffile.h"
#include "model/graph/graph.h"
#include "testing/check.h"

using gps::doc::FromLink;
using gps::doc::IsLink;
using gps::doc::LinkTo;
using gps::doc::WriteConf;
using gps::model::Graph;

namespace {

// count elements in a row.
Graph Chain(int count) {
  Graph g;
  const auto name = [](int i) { return "queue_" + std::to_string(i); };
  for (int i = 0; i < count; ++i) {
    g.Add(Graph::Element{name(i), "queue", "", {}, {}, {}});
    if (i > 0) g.Add(Graph::Link{{name(i - 1), "src"}, {name(i), "sink"}, "", {}});
  }
  return g;
}

Graph With(const std::string& value) {
  Graph g;
  g.Add(Graph::Element{"a", "filesrc", "", {{"location", value}}, {}, {}});
  return g;
}

// As a file keeps it.
std::string Kept(const Graph& graph) {
  const auto read = gps::doc::ReadConf(WriteConf(graph));
  return WriteConf(std::get<Graph>(read));
}

void ThereAndBack(const Graph& graph) {
  const std::string link = LinkTo(graph).url;
  GPS_CHECK(IsLink(link));
  GPS_CHECK(link.find_first_of(" \n=", link.find('#') + 3) == std::string::npos);
  const auto back = FromLink("  <" + link + ">\n");
  const auto* why = std::get_if<std::string>(&back);
  GPS_CHECK_EQ(why ? *why : WriteConf(std::get<Graph>(back)), Kept(graph));
}

std::string Refused(const std::string& link) {
  const auto back = FromLink(link);
  const auto* why = std::get_if<std::string>(&back);
  return why ? *why : "opened";
}

}  // namespace

int main() {
  std::puts("-- there and back");
  ThereAndBack(Graph{});
  ThereAndBack(Chain(24));
  ThereAndBack(With("ğü \"x\"\n\\"));
  ThereAndBack(With(std::string(1000, 'a')));  // the same again and again
  std::string all;                              // nothing the same
  for (int i = 0; i < 700; ++i) {
    all += static_cast<char>(33 + (i * i + 7 * i) % 90);
  }
  ThereAndBack(With(all));

  std::puts("-- it is short");
  GPS_CHECK(LinkTo(Chain(24)).url.size() < 1000);

  std::puts("-- what is private stays here, and it is said");
  const auto cam = LinkTo(With("rtsp://ana:secret@10.0.0.4/live"));
  GPS_CHECK_EQ(cam.left_out.size(), std::size_t{1});
  GPS_CHECK(!gps::testing::Contains(WriteConf(std::get<Graph>(FromLink(cam.url))),
                                    "secret"));

  std::puts("-- a link that was sent once");
  const std::string sent =
      "https://mevlt01001.github.io/GstPipeStudio/view/"
      "#p=AbcAAK2zAQAwgrMBADCNTgEAMI5OAalvAYNGAI2_AIXXAIi3AA";
  GPS_CHECK_EQ(LinkTo(Chain(2)).url, sent);
  GPS_CHECK_EQ(WriteConf(std::get<Graph>(FromLink(sent))), Kept(Chain(2)));

  std::puts("-- one that is damaged, and one of a time to come");
  const std::string whole = LinkTo(Chain(4)).url;
  const std::string not_whole =
      "This link is not whole: copy it again, to its last character";
  for (std::size_t size = whole.find('#') + 3; size + 1 < whole.size();
       ++size) {
    GPS_CHECK_EQ(Refused(whole.substr(0, size)), not_whole);
  }
  GPS_CHECK_EQ(Refused("#p=AAAAAAAA"), not_whole);
  GPS_CHECK_EQ(Refused("#p=AQMAAID__w"), not_whole);  // from before the start
  GPS_CHECK(gps::testing::Contains(Refused("#p=AgAAAAAA"), "newer"));

  std::puts("-- what is no link");
  GPS_CHECK(!IsLink("gst-launch-1.0 playbin uri=http://a/#p=b"));
  GPS_CHECK(!IsLink("souphttpsrc location=http://a/#p=b ! fakesink"));
  GPS_CHECK(!IsLink("https://mevlt01001.github.io/GstPipeStudio/view/"));
  GPS_CHECK(!IsLink("") && IsLink("#p=AQ"));
  return gps::testing::Finish("sharelink_test");
}
