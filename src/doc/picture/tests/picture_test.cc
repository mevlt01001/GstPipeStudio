// picture_test.cc – what of a pipeline is in its picture, that nothing in a
// document breaks the SVG, and its light and dark.
// SPDX-License-Identifier: MIT
#include "doc/picture/picture.h"

#include <cstddef>
#include <cstdio>
#include <map>
#include <string>
#include <utility>

#include "colors/colors.h"
#include "doc/picture/letters.h"
#include "model/graph/graph.h"
#include "testing/check.h"

namespace {

using gps::doc::PictureOf;
using gps::doc::PictureScheme;
using gps::model::Graph;
using gps::testing::Contains;

void Add(Graph& g, const std::string& name, const std::string& factory,
         std::map<std::string, std::string> props = {}) {
  g.Add(Graph::Element{name, factory, "", std::move(props), {}, {}});
}

void Link(Graph& g, const std::string& src, const std::string& sink,
          const std::string& caps = "") {
  g.Add(Graph::Link{{src, "src", -1}, {sink, "sink"}, caps, {}});
}

std::string Title(const std::string& svg) {
  const std::string open = "<title>";
  const std::size_t from = svg.find(open) + open.size();
  return svg.substr(from, svg.find("</title>") - from);
}

}  // namespace

int main() {
  std::puts("-- a box: its name, its factory, its linked pads, what was set");
  Graph g;
  Add(g, "camera", "videotestsrc", {{"pattern", "ball"}});
  Add(g, "videoconvert_1", "videoconvert");
  Add(g, "autovideosink_2", "autovideosink");
  Link(g, "camera", "videoconvert_1", "video/x-raw, width=640, height=360");
  Link(g, "videoconvert_1", "autovideosink_2");
  const std::string svg = PictureOf(g);
  GPS_CHECK(svg.starts_with("<svg xmlns=\"http://www.w3.org/2000/svg\""));
  GPS_CHECK(Contains(svg, "role=\"img\""));
  GPS_CHECK_EQ(Title(svg), "videotestsrc → videoconvert → autovideosink");
  for (const char* text :
       {">camera<", ">videotestsrc<", ">src<", ">sink<",
        "<tspan class=\"muted\">pattern=</tspan>ball<", ">640×360<"}) {
    GPS_CHECK(Contains(svg, text));
  }
  GPS_CHECK_EQ(PictureOf(g), svg);  // the same bytes

  std::puts("-- what flowed stands on a link instead of what it asks for");
  const std::string flowed = PictureOf(
      g, {{{"camera", "src", -1},
           "video/x-raw, width=(int)1920, height=(int)1080, format=(string)"
           "NV12"}});
  GPS_CHECK(Contains(flowed, ">1920×1080<") && Contains(flowed, ">NV12<") &&
            !Contains(flowed, ">640×360<"));

  std::puts("-- light and dark, or one of them");
  const auto& light = gps::colors::Light();
  const auto& dark = gps::colors::Dark();
  const std::string media = "@media(prefers-color-scheme:dark)";
  GPS_CHECK(svg.find(light.background) < svg.find(media));
  GPS_CHECK(svg.find(dark.background) > svg.find(media));
  const std::string only_light = PictureOf(g, {}, PictureScheme::kLight);
  const std::string only_dark = PictureOf(g, {}, PictureScheme::kDark);
  GPS_CHECK(Contains(only_light, light.background) &&
            !Contains(only_light, dark.background));
  GPS_CHECK(Contains(only_dark, dark.background) &&
            !Contains(only_dark, light.background));
  GPS_CHECK(!Contains(only_light, media) && !Contains(only_dark, media));

  std::puts("-- branches: each link once in the sentence");
  Graph tee;
  Add(tee, "t", "tee");
  Add(tee, "s", "videotestsrc");
  Add(tee, "a", "autovideosink");
  Add(tee, "q", "queue");
  Add(tee, "f", "filesink");
  Link(tee, "s", "t");
  tee.Add(Graph::Link{{"t", "src_%u", 0}, {"a", "sink"}, "", {}});
  tee.Add(Graph::Link{{"t", "src_%u", 1}, {"q", "sink"}, "", {}});
  Link(tee, "q", "f");
  GPS_CHECK_EQ(Title(PictureOf(tee)),
               "videotestsrc → tee → autovideosink; tee → queue → filesink");

  std::puts("-- a reference, a pad's properties, NVIDIA's mark, many of them");
  Graph more;
  Add(more, "mix", "nvcompositor",
      {{"a", "1"}, {"b", "2"}, {"c", "3"}, {"d", "4"}, {"e", "5"}});
  more.Add(Graph::Template{
      "cam", {{"template", "front door"}, {"prop.url", "rtsp://x"}}});
  more.Add(Graph::Link{
      {"cam", "dec.src", -1}, {"mix", "sink_%u"}, "", {{"xpos", "640"}}});
  const std::string many = PictureOf(more);
  GPS_CHECK_EQ(Title(many), "template front door → nvcompositor");
  GPS_CHECK(Contains(many, "class=\"reference\"") &&
            Contains(many, "url=</tspan>rtsp://x<"));
  GPS_CHECK(!Contains(svg, "class=\"reference\"") &&
            !Contains(svg, "class=\"nvidia\""));
  GPS_CHECK(Contains(many, "class=\"nvidia\""));
  GPS_CHECK(Contains(many, "+2 more<") && !Contains(many, "e=</tspan>"));
  more.elements()[0].props = {};
  GPS_CHECK(Contains(PictureOf(more), "sink_0::xpos=</tspan>640<"));

  std::puts("-- nothing in a document breaks it, long texts lose their middle");
  Graph bad;
  Add(bad, "x</text><script>alert(1)</script>", "a&b\"'",
      {{"on\nload", "\x01\xFF]]>"}, {"path", std::string(500, 'm') + "END"}});
  const std::string safe = PictureOf(bad);
  GPS_CHECK(!Contains(safe, "<script") && !Contains(safe, "]]>"));
  GPS_CHECK(Contains(safe, "&lt;/text") && Contains(safe, "a&amp;b"));
  GPS_CHECK(Contains(safe, "on load=</tspan> \xEF\xBF\xBD]]&gt;<"));
  GPS_CHECK(safe.find_first_of("\x01\xFF") == std::string::npos);
  GPS_CHECK(Contains(safe, "…m") && Contains(safe, "END<"));
  GPS_CHECK(safe.size() < 5000);
  const gps::doc::Font font{10};
  for (const char* text :
       {"location=/home/a/b.mp4", "görüntü → 日本語", "WWWW"}) {
    const double room = gps::doc::WidthOf(text, font) - 1;
    const std::string cut = gps::doc::Fitted(text, room, font);
    GPS_CHECK(Contains(cut, "…") && gps::doc::WidthOf(cut, font) <= room);
    GPS_CHECK_EQ(gps::doc::Drawable(cut), cut);  // no letter was torn
    GPS_CHECK_EQ(gps::doc::Fitted(text, room + 1, font), text);
  }

  std::puts("-- nothing, a loop, a link to nowhere");
  GPS_CHECK_EQ(Title(PictureOf(Graph{})), "An empty pipeline");
  Graph loop;
  Add(loop, "a", "queue");
  Add(loop, "b", "identity");
  Link(loop, "a", "b");
  Link(loop, "b", "a");
  Link(loop, "b", "gone");
  GPS_CHECK_EQ(Title(PictureOf(loop)), "queue → identity → queue");
  return gps::testing::Finish("picture_test");
}
