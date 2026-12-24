// picture.cc – see picture.h. A box as on the window's canvas: its name and
// what it is on top, then a row for each pad that has a link, sinks on the
// left, srcs on the right; the properties that were set stand below.
// SPDX-License-Identifier: MIT
#include "doc/picture/picture.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "colors/colors.h"
#include "doc/diagram/diagram.h"
#include "doc/picture/letters.h"
#include "layoutengine/layoutengine.h"
#include "model/capswords/capswords.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"
#include "nvidia/badge/badge.h"

namespace gps::doc {
namespace {

constexpr Font kName{13, true};
constexpr Font kText{12};   // what a box is, its pads
constexpr Font kSmall{11};  // properties, a link's words

constexpr double kMargin = 24;       // round the pipeline
constexpr double kHeader = 40;       // the name and what it is
constexpr double kRow = 20;          // a pad
constexpr double kLine = 15;         // a property, a line of a link's words
constexpr double kInset = 10;        // text from the box's edge
constexpr double kAround = 6;        // over the properties, and under them
constexpr double kBetweenPads = 18;  // a row's two names
constexpr double kDot = 4;           // a pad's radius
constexpr double kMark = 3;          // NVIDIA's mark's
constexpr double kNarrowest = 90;    // what a box has for its text
constexpr double kWidest = 230;
constexpr double kWordsWidest = 110;
constexpr double kOverLink = 6;        // a link's words
constexpr double kOut = 14;            // a link's way out of a box, round it
constexpr std::size_t kMostLines = 5;  // of properties

struct Property {
  std::string name;
  std::string value;
};

struct Pad {
  std::string name;   // as the graph has it
  std::string shown;  // cut, when it is long
};

struct Box {
  std::string id;
  std::string title;  // the id, cut
  std::string what;   // its factory, "template front_end"
  bool reference = false;
  bool nvidia = false;
  std::vector<Pad> sinks;
  std::vector<Pad> srcs;
  std::vector<Property> set;    // every one
  std::vector<Property> lines;  // those shown, cut
  layoutengine::Placed at;
  double width = 0;
  double height = 0;
};

// A pad's middle, below its box's top.
double MiddleOfRow(std::size_t row) {
  return kHeader + kRow * (static_cast<double>(row) + 0.5);
}

std::vector<Box> BoxesIn(const model::Graph& graph) {
  std::vector<Box> boxes;
  std::map<std::string, std::size_t> index;
  for (const DiagramBox& d : BoxesOf(graph, {})) {
    Box box;
    box.id = d.id;
    for (const auto& pad : d.pads) {
      (pad.is_src ? box.srcs : box.sinks).push_back({pad.name, ""});
    }
    index[d.id] = boxes.size();
    boxes.push_back(std::move(box));
  }
  for (const model::Graph::Element& e : graph.elements()) {
    Box& box = boxes[index.at(e.name)];
    box.what = Drawable(e.factory);
    box.nvidia = nvidia::Badge("", e.factory);
    for (const auto& [name, value] : e.props) box.set.push_back({name, value});
  }
  for (const model::Graph::Template& t : graph.templates()) {
    if (!graph.IsReference(t)) continue;
    Box& box = boxes[index.at(t.id)];
    const std::string* name = t.Get("template");
    box.what = "template " + Drawable(name ? *name : "");
    box.reference = true;
    for (const auto& [key, value] : t.keys) {
      constexpr std::string_view kSet = "prop.";
      if (key.starts_with(kSet)) {
        box.set.push_back({key.substr(kSet.size()), value});
      }
    }
  }
  model::SinkNames names;
  for (const model::Graph::Link& l : graph.links()) {
    const std::string pad = names.Next(l.sink);
    const auto it = index.find(l.sink.element);
    if (it == index.end()) continue;
    for (const auto& [name, value] : l.sink_pad_props) {
      boxes[it->second].set.push_back({pad + "::" + name, value});
    }
  }
  return boxes;
}

// How big a box is; its texts are cut to what goes into the widest.
void Measure(Box& box) {
  const auto widest = [](std::vector<Pad>& pads) {
    double width = 0;
    for (Pad& p : pads) {
      p.shown = Drawable(p.name);
      width = std::max(width, WidthOf(p.shown, kText));
    }
    return width;
  };
  const double sinks = widest(box.sinks);
  const double srcs = widest(box.srcs);
  const double between =
      box.sinks.empty() || box.srcs.empty() ? 0 : kBetweenPads;
  const double mark = box.nvidia ? 3 * kMark : 0;
  box.title = Drawable(box.id);
  double wanted =
      std::max({WidthOf(box.title, kName) + mark, WidthOf(box.what, kText),
                sinks + between + srcs, kNarrowest});

  // Of many properties the first, and how many there are besides.
  const std::size_t shown =
      box.set.size() > kMostLines ? kMostLines - 1 : box.set.size();
  for (std::size_t i = 0; i < shown; ++i) {
    box.lines.push_back(
        {Drawable(box.set[i].name) + "=", Drawable(box.set[i].value)});
    wanted = std::max(wanted, WidthOf(box.lines[i].name, kSmall) +
                                  WidthOf(box.lines[i].value, kSmall));
  }

  const double room = std::min(std::ceil(wanted), kWidest);
  box.title = Fitted(box.title, room - mark, kName);
  box.what = Fitted(box.what, room, kText);
  const double half = (room - between) / 2;
  for (Pad& p : box.sinks) {
    p.shown = Fitted(p.shown, std::max(half, room - between - srcs), kText);
  }
  for (Pad& p : box.srcs) {
    p.shown = Fitted(p.shown, std::max(half, room - between - sinks), kText);
  }
  for (Property& line : box.lines) {  // the value first: it has at least half
    line.value =
        Fitted(line.value,
               std::max(room / 2, room - WidthOf(line.name, kSmall)), kSmall);
    line.name = Fitted(line.name, room - WidthOf(line.value, kSmall), kSmall);
  }
  if (shown < box.set.size()) {
    box.lines.push_back(
        {"+" + std::to_string(box.set.size() - shown) + " more", ""});
  }

  box.width = room + 2 * kInset;
  box.height = kHeader + kRow * static_cast<double>(std::max(box.sinks.size(),
                                                             box.srcs.size()));
  if (!box.lines.empty()) {
    box.height += 2 * kAround + kLine * static_cast<double>(box.lines.size());
  }
}

const Box* Find(const std::vector<Box>& boxes, const std::string& id) {
  for (const Box& b : boxes) {
    if (b.id == id) return &b;
  }
  return nullptr;
}

// ---- which way a link runs

struct Point {
  double x = 0;
  double y = 0;
};
using Way = std::vector<Point>;

// Where a link meets its box.
std::optional<Point> PadOf(const Box& box, const std::string& name,
                           bool is_src) {
  const std::vector<Pad>& pads = is_src ? box.srcs : box.sinks;
  for (std::size_t i = 0; i < pads.size(); ++i) {
    if (pads[i].name != name) continue;
    return Point{box.at.x + (is_src ? box.width : 0),
                 box.at.y + MiddleOfRow(i)};
  }
  return std::nullopt;
}

// Across, down or up, across; a sink behind its src is gone round, between the
// two boxes or below both.
Way WayOf(const Box& a, const Box& b, Point from, Point to) {
  if (from.y == to.y && from.x < to.x) return {from, to};
  if (to.x - from.x >= 2 * kOut) {
    const double middle = std::round((from.x + to.x) / 2);
    return {from, {middle, from.y}, {middle, to.y}, to};
  }
  const double a_foot = a.at.y + a.height;
  const double b_foot = b.at.y + b.height;
  const double lane = a_foot < b.at.y   ? std::round((a_foot + b.at.y) / 2)
                      : b_foot < a.at.y ? std::round((b_foot + a.at.y) / 2)
                                        : std::max(a_foot, b_foot) + kOut;
  return {from,
          {from.x + kOut, from.y},
          {from.x + kOut, lane},
          {to.x - kOut, lane},
          {to.x - kOut, to.y},
          to};
}

// Each link's way, in the graph's order; none for one without its boxes.
std::vector<Way> WaysOf(const model::Graph& graph,
                        const std::vector<Box>& boxes) {
  std::vector<Way> ways;
  for (const model::Graph::Link& l : graph.links()) {
    Way& way = ways.emplace_back();
    const Box* a = Find(boxes, l.src.element);
    const Box* b = Find(boxes, l.sink.element);
    if (!a || !b) continue;
    const auto from = PadOf(*a, l.src.template_name, true);
    const auto to = PadOf(*b, l.sink.name, false);
    if (from && to) way = WayOf(*a, *b, *from, *to);
  }
  return ways;
}

// The middle of a way's longest level piece.
Point MiddleOf(const Way& way) {
  Point middle = way.front();
  double longest = -1;
  for (std::size_t i = 1; i < way.size(); ++i) {
    const double length = std::abs(way[i].x - way[i - 1].x);
    if (length <= longest) continue;
    longest = length;
    middle = {(way[i].x + way[i - 1].x) / 2, way[i].y};
  }
  return middle;
}

// ----

struct Words {
  std::vector<std::string> lines;
  double width = 0;
  Point at;  // the foot of the last one, its middle
};

// What a link carries, over it and off the boxes it joins.
Words WordsOver(const Way& way, const std::string& caps) {
  Words words;
  for (const std::string& line : model::WordsOf(caps).brief) {
    words.lines.push_back(Fitted(Drawable(line), kWordsWidest, kSmall));
    words.width = std::max(words.width, WidthOf(words.lines.back(), kSmall));
  }
  words.at = MiddleOf(way);
  words.at.y -= kOverLink;
  const double half = words.width / 2 + kDot + 2;
  const double left = way.front().x + half;
  const double right = way.back().x - half;
  if (left <= right) words.at.x = std::clamp(words.at.x, left, right);
  return words;
}

// ---- the sentence

// "videotestsrc → tee → queue → autovideosink; tee → queue → filesink": each
// link once, a branch after the chain it leaves.
std::string SentenceOf(const model::Graph& graph,
                       const std::vector<Box>& boxes) {
  std::map<std::string, std::deque<std::string>> onward;  // links not said yet
  std::set<std::string> fed;
  for (const model::Graph::Link& l : graph.links()) {
    if (!Find(boxes, l.src.element) || !Find(boxes, l.sink.element)) continue;
    onward[l.src.element].push_back(l.sink.element);
    fed.insert(l.sink.element);
  }
  std::string sentence;
  std::vector<std::string> said;  // in the order they were
  const auto known = [&said](const std::string& id) {
    return std::ranges::find(said, id) != said.end();
  };
  const auto say = [&](std::string id) {
    sentence += (sentence.empty() ? "" : "; ") + Find(boxes, id)->what;
    if (!known(id)) said.push_back(id);
    while (!onward[id].empty()) {
      const std::string next = onward[id].front();
      onward[id].pop_front();
      sentence += " → " + Find(boxes, next)->what;
      if (known(next)) return;  // it joins what was said
      said.push_back(next);
      id = next;
    }
  };
  const auto say_from = [&](const std::string& id) {
    if (known(id)) return;
    const std::size_t before = said.size();
    say(id);
    for (std::size_t i = before; i < said.size(); ++i) {
      while (!onward[said[i]].empty()) say(said[i]);
    }
  };
  for (const Box& b : boxes) {
    if (!fed.contains(b.id)) say_from(b.id);
  }
  for (const Box& b : boxes) say_from(b.id);  // a loop has no beginning
  return sentence;
}

// ---- the SVG's words

// At most one digit after the point.
std::string Num(double value) {
  const std::int64_t tenths = std::llround(std::abs(value) * 10);
  std::string out = value < 0 && tenths != 0 ? "-" : "";
  out += std::to_string(tenths / 10);
  if (tenths % 10 != 0) out += "." + std::to_string(tenths % 10);
  return out;
}

std::string Escaped(std::string_view text) {
  std::string out;
  for (const char c : text) {
    if (c == '&') {
      out += "&amp;";
    } else if (c == '<') {
      out += "&lt;";
    } else if (c == '>') {
      out += "&gt;";
    } else {
      out += c;
    }
  }
  return out;
}

std::string Attribute(const char* name, double value) {
  return std::string(" ") + name + "=\"" + Num(value) + "\"";
}

std::string Class(std::string_view names) {
  if (names.empty()) return "";
  return " class=\"" + std::string(names) + "\"";
}

std::string TextAt(std::string_view names, double x, double y,
                   const std::string& svg) {
  return "<text" + Class(names) + Attribute("x", x) + Attribute("y", y) + ">" +
         svg + "</text>\n";
}

std::string Circle(std::string_view names, double x, double y, double radius) {
  return "<circle" + Class(names) + Attribute("cx", x) + Attribute("cy", y) +
         Attribute("r", radius) + "/>\n";
}

std::string Path(std::string_view names, const std::string& d) {
  return "<path" + Class(names) + " d=\"" + d + "\"/>\n";
}

std::string Draw(const Way& way) {
  std::string d = "M" + Num(way[0].x) + " " + Num(way[0].y);
  for (std::size_t i = 1; i < way.size(); ++i) {
    d += way[i].y == way[i - 1].y ? "H" + Num(way[i].x) : "V" + Num(way[i].y);
  }
  return Path("link", d);
}

std::string Draw(const Words& words) {
  std::string out;
  double y = words.at.y - kLine * static_cast<double>(words.lines.size() - 1);
  for (const std::string& line : words.lines) {
    out += TextAt("words", words.at.x, y, Escaped(line));
    y += kLine;
  }
  return out;
}

std::string Draw(const Box& box) {
  const double w = box.width;
  const std::string right = "H" + Num(w);
  std::string out = "<g transform=\"translate(" + Num(box.at.x) + " " +
                    Num(box.at.y) + ")\">\n<rect" + Class("box") +
                    Attribute("width", w) + Attribute("height", box.height) +
                    " rx=\"8\"/>\n";
  if (box.reference) {  // round where the box is
    const bool alone = box.height == kHeader;
    out += Path("reference",
                "M.5 " +
                    (alone ? Num(kHeader - 8) + "a7.5 7.5 0 0 0 7.5 7.5H" +
                                 Num(w - 8) + "a7.5 7.5 0 0 0 7.5-7.5"
                           : Num(kHeader) + "H" + Num(w - 0.5)) +
                    "V8a7.5 7.5 0 0 0-7.5-7.5H8a7.5 7.5 0 0 0-7.5 7.5z");
  }
  out += TextAt("name", kInset, 17, Escaped(box.title));
  if (box.nvidia) {
    out += Circle("nvidia", kInset + WidthOf(box.title, kName) + 2 * kMark,
                  12.5, kMark);
  }
  out += TextAt("muted", kInset, 32, Escaped(box.what));

  double y = kHeader;
  const double rows =
      kRow * static_cast<double>(std::max(box.sinks.size(), box.srcs.size()));
  if (rows > 0) {
    out += Path("rule", "M0 " + Num(y) + right);
    y += rows;
  }
  if (!box.lines.empty()) {
    out += Path("rule", "M0 " + Num(y) + right);
    y += kAround;
  }
  for (const Property& line : box.lines) {
    y += kLine;
    out += TextAt("small", kInset, y - 4,
                  "<tspan class=\"muted\">" + Escaped(line.name) + "</tspan>" +
                      Escaped(line.value));
  }
  for (const bool is_src : {false, true}) {
    const std::vector<Pad>& pads = is_src ? box.srcs : box.sinks;
    for (std::size_t i = 0; i < pads.size(); ++i) {
      out += Circle("pad", is_src ? w : 0, MiddleOfRow(i), kDot);
      out += TextAt(is_src ? "end" : "", is_src ? w - kInset : kInset,
                    MiddleOfRow(i) + 4, Escaped(pads[i].shown));
    }
  }
  return out + "</g>\n";
}

std::string Colored(const colors::Roles<const char*>& c) {
  std::string out;
  const auto put = [&out](const char* names, const char* what,
                          const char* color) {
    out += std::string(names) + "{" + what + ":" + color + "}";
  };
  put("text", "fill", c.text);
  put(".muted,.words", "fill", c.muted);
  put(".paper", "fill", c.background);
  put(".words", "stroke", c.background);
  put(".box,.pad", "fill", c.panel);
  put(".box,.rule", "stroke", c.line);
  put(".reference", "fill", c.template_header);
  put(".pad", "stroke", c.accent);
  put(".link", "stroke", c.link);
  put(".nvidia", "fill", c.nvidia);
  return out;
}

std::string Style(PictureScheme scheme) {
  std::string out =
      "<style>\n"
      "text{font:" +
      Num(kText.size) +
      "px system-ui,'Segoe UI',Ubuntu,'Noto Sans','DejaVu Sans',Helvetica,"
      "Arial,sans-serif}.name{font-size:" +
      Num(kName.size) +
      "px;font-weight:600}.small,.words{font-size:" + Num(kSmall.size) +
      "px}\n"
      ".end{text-anchor:end}.words{text-anchor:middle;paint-order:stroke;"
      "stroke-width:4px;stroke-linejoin:round}\n"
      ".link{fill:none;stroke-width:2;stroke-linejoin:round}.pad{stroke-width:"
      "2}\n";
  out += Colored(scheme == PictureScheme::kDark ? colors::Dark()
                                                : colors::Light());
  if (scheme == PictureScheme::kBoth) {
    out +=
        "\n@media(prefers-color-scheme:dark){" + Colored(colors::Dark()) + "}";
  }
  return out + "\n</style>\n";
}

// The paper, and what is drawn on it.
std::string Svg(double left, double top, double width, double height,
                const std::string& title, PictureScheme scheme,
                const std::string& drawn) {
  return "<svg xmlns=\"http://www.w3.org/2000/svg\" role=\"img\"" +
         Attribute("width", width) + Attribute("height", height) +
         " viewBox=\"" + Num(left) + " " + Num(top) + " " + Num(width) + " " +
         Num(height) + "\">\n<title>" + Escaped(title) + "</title>\n" +
         Style(scheme) + "<rect" + Class("paper") + Attribute("x", left) +
         Attribute("y", top) + Attribute("width", width) +
         Attribute("height", height) + " rx=\"12\"/>\n" + drawn + "</svg>\n";
}

}  // namespace

std::string PictureOf(const model::Graph& graph,
                      const std::map<model::SrcPadKey, std::string>& flows,
                      PictureScheme scheme) {
  std::vector<Box> boxes = BoxesIn(graph);
  if (boxes.empty()) {
    const std::string empty = "An empty pipeline";
    return Svg(0, 0, 240, 72, empty, scheme,
               "<text class=\"muted\" x=\"120\" y=\"40\" "
               "text-anchor=\"middle\">" +
                   empty + "</text>\n");
  }

  std::map<std::string, BoxSize> sizes;
  for (Box& b : boxes) {
    Measure(b);
    sizes[b.id] = {b.width, b.height};
  }
  const auto places = Placement(graph, sizes);
  double left = std::numeric_limits<double>::infinity();
  double top = left;
  double right = -left;
  double bottom = -left;
  const auto cover = [&](double x, double y) {
    left = std::min(left, x);
    top = std::min(top, y);
    right = std::max(right, x);
    bottom = std::max(bottom, y);
  };
  std::string drawn_boxes;
  for (Box& b : boxes) {
    b.at = places.at(b.id);
    b.at = {std::round(b.at.x), std::round(b.at.y)};
    cover(b.at.x, b.at.y);
    cover(b.at.x + b.width, b.at.y + b.height);
    drawn_boxes += Draw(b);
  }

  const std::vector<Way> ways = WaysOf(graph, boxes);
  std::string drawn_links;
  std::string drawn_words;
  for (std::size_t i = 0; i < ways.size(); ++i) {
    if (ways[i].empty()) continue;
    for (const auto& p : ways[i]) cover(p.x, p.y);
    drawn_links += Draw(ways[i]);
    const model::Graph::Link& l = graph.links()[i];
    const auto flowed = flows.find(l.src);
    const std::string& caps = flowed == flows.end() ? l.caps : flowed->second;
    if (caps.empty()) continue;
    const Words words = WordsOver(ways[i], caps);
    cover(words.at.x - words.width / 2,
          words.at.y - kLine * static_cast<double>(words.lines.size()));
    cover(words.at.x + words.width / 2, words.at.y);
    drawn_words += Draw(words);
  }

  return Svg(left - kMargin, top - kMargin, right - left + 2 * kMargin,
             bottom - top + 2 * kMargin, SentenceOf(graph, boxes), scheme,
             drawn_links + drawn_boxes + drawn_words);
}

}  // namespace gps::doc
