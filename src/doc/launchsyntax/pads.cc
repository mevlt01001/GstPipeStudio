// pads.cc – which pads a link joins, and the plan that comes of it.
// SPDX-License-Identifier: MIT
#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "doc/launchsyntax/launchsyntax.h"
#include "model/caps/caps.h"
#include "model/catalog/catalog.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"

namespace gps::doc {
namespace {

using model::PadPresence;
using Templates = std::vector<model::PadTemplateInfo>;

// The pads of elements whose pads are not just "sink" and "src".
struct Usual {
  std::string_view factories;  // each between spaces
  std::string_view sinks, srcs;
  PadPresence src_presence;
};
constexpr auto kAlways = PadPresence::kAlways;
constexpr auto kSometimes = PadPresence::kSometimes;
constexpr auto kRequest = PadPresence::kRequest;
constexpr std::array kUsual{
    Usual{" tee output-selector nvstreamdemux ", "sink", "src_%u", kRequest},
    Usual{" compositor glvideomixer videomixer nvcompositor audiomixer adder "
          "interleave audiointerleave funnel concat input-selector nvstreammux "
          "nvdsmetamux ",
          "sink_%u", "src", kAlways},
    Usual{" decodebin parsebin uridecodebin deinterleave multipartdemux "
          "hlsdemux ",
          "sink", "src_%u", kSometimes},
    Usual{" rtspsrc sdpdemux ", "sink", "stream_%u", kSometimes},
    Usual{" nvurisrcbin ", "sink", "vsrc_%u", kSometimes},
    Usual{" qtdemux matroskademux avidemux decodebin3 uridecodebin3 ", "sink",
          "video_%u audio_%u", kSometimes},
    Usual{" flvdemux ", "sink", "video audio", kSometimes},
    Usual{" mp4mux qtmux matroskamux webmmux avimux oggmux ",
          "video_%u audio_%u", "src", kAlways},
    Usual{" flvmux hlssink2 ", "video audio", "src", kAlways},
    Usual{" splitmuxsink ", "video audio_%u", "src", kAlways},
    Usual{" mpegtsmux ", "sink_%d", "src", kAlways},
    Usual{" timeoverlay clockoverlay ", "video_sink", "src", kAlways},
    Usual{" textoverlay ", "video_sink text_sink", "src", kAlways},
};

std::vector<std::string> Split(std::string_view words) {
  std::vector<std::string> out;
  while (!words.empty()) {
    const std::size_t end = std::min(words.find(' '), words.size());
    if (end > 0) out.emplace_back(words.substr(0, end));
    words.remove_prefix(std::min(end + 1, words.size()));
  }
  return out;
}

Templates UsualPads(const std::string& factory) {
  Usual pads{"", "sink", "src", kAlways};
  for (const Usual& u : kUsual) {
    if (u.factories.find(" " + factory + " ") != std::string_view::npos) {
      pads = u;
    }
  }
  Templates out;
  const auto add = [&out](std::string_view names, bool is_src,
                          PadPresence presence) {
    for (const std::string& name : Split(names)) {
      model::PadTemplateInfo& t = out.emplace_back();
      t.name = name;
      t.is_src = is_src;
      t.presence = model::IsTemplateName(name) && !is_src ? kRequest : presence;
    }
  };
  add(pads.sinks, false, pads.sinks == "video audio" ? kRequest : kAlways);
  add(pads.srcs, true, pads.src_presence);
  return out;
}

bool Has(std::string_view text, std::string_view part) {
  return text.find(part) != std::string_view::npos;
}

// Sound or picture, told by an element's or a pad's name: "audio/", "video/",
// or "" when it does not say.
std::string KindIn(std::string_view name) {
  for (const std::string_view sound :
       {"audio", "aac", "opus", "mp3", "lame", "vorbis", "flac", "speex", "law",
        "alsa", "pulse"}) {
    if (Has(name, sound)) return "audio/";
  }
  for (const std::string_view picture :
       {"video", "264", "265", "vp8", "vp9", "av1", "jpeg", "mpeg4", "v4l2",
        "camera"}) {
    if (Has(name, picture)) return "video/";
  }
  return "";
}

// The number in "sink_1" of "sink_%u"; nothing for a pad without one, or with
// more than one.
std::optional<int> NumberOf(const std::string& pad,
                            const std::string& template_name) {
  const std::size_t slot = template_name.find('%');
  if (slot == std::string::npos ||
      template_name.find('%', slot + 1) != std::string::npos) {
    return std::nullopt;
  }
  int number = 0;
  std::size_t i = slot;
  while (i < pad.size() && i < slot + 8 && pad[i] >= '0' && pad[i] <= '9') {
    number = number * 10 + (pad[i++] - '0');
  }
  return i == slot ? std::nullopt : std::optional(number);
}

// What passes a place: what it can be, or only whether it is sound or picture.
struct Passing {
  std::vector<model::CapsStructure> structures;
  std::string kind;
};

std::string KindOf(const std::vector<model::CapsStructure>& structures) {
  std::string kind;
  for (const model::CapsStructure& s : structures) {
    const std::string one = s.media.substr(0, s.media.find('/') + 1);
    if (!kind.empty() && one != kind) return "";
    kind = one;
  }
  return kind;
}

bool Fits(const model::PadTemplateInfo& pad, const Passing& passing) {
  if (!pad.structures.empty() && !passing.structures.empty()) {
    return model::MayMeet(pad.structures, passing.structures);
  }
  const std::string mine =
      pad.structures.empty() ? KindIn(pad.name) : KindOf(pad.structures);
  const std::string other =
      passing.structures.empty() ? passing.kind : KindOf(passing.structures);
  return mine.empty() || other.empty() || mine == other;
}

class Joiner {
 public:
  Joiner(const Described& described, const TemplatesOf& templates_of)
      : described_(described) {
    for (const Described::Element& e : described.elements) {
      Templates pads = templates_of ? templates_of(e.factory) : Templates{};
      known_.push_back(!pads.empty());
      pads_.push_back(pads.empty() ? UsualPads(e.factory) : std::move(pads));
    }
  }

  std::vector<Joined> Join() {
    std::vector<model::PadTemplateInfo> srcs, sinks;
    for (const Described::Link& l : described_.links) {
      srcs.push_back(Template(l, true));
      sinks.push_back(Template(l, false));
    }
    const std::vector<int> src_numbers = Numbers(srcs, true);
    const std::vector<int> sink_numbers = Numbers(sinks, false);
    std::vector<Joined> out;
    for (std::size_t i = 0; i < described_.links.size(); ++i) {
      const Described::Link& l = described_.links[i];
      const auto pad_name = [](const Described::End& end,
                               const model::PadTemplateInfo& pad, int number) {
        if (!end.pad.empty()) return end.pad;
        const std::string name =
            model::ExpandSlot(pad.name, static_cast<unsigned>(number));
        return name.empty() ? pad.name : name;
      };
      Joined& joined = out.emplace_back();
      joined.requested = srcs[i].presence == kRequest;
      joined.src = model::SrcKeyOf(
          "", pad_name(l.src, srcs[i], src_numbers[i]), srcs[i].name,
          srcs[i].presence == kAlways,
          joined.requested ? Rank(src_numbers, srcs, i) : src_numbers[i]);
      joined.sink_pad = pad_name(l.sink, sinks[i], sink_numbers[i]);
      joined.sink = model::SinkKeyOf("", joined.sink_pad, sinks[i].name,
                                     sinks[i].presence);
    }
    return out;
  }

 private:
  const Described::End& EndOf(const Described::Link& l, bool is_src) const {
    return is_src ? l.src : l.sink;
  }

  // The template of a link's src or sink pad.
  model::PadTemplateInfo Template(const Described::Link& link, bool is_src) {
    const auto& [element, pad] = EndOf(link, is_src);
    std::vector<const model::PadTemplateInfo*> mine;
    for (const model::PadTemplateInfo& t : pads_[element]) {
      if (t.is_src != is_src) continue;
      if (!pad.empty() && model::FitsTemplate(pad, t.name)) return t;
      mine.push_back(&t);
    }
    if (!pad.empty()) return Named(pad, is_src);
    const auto links =
        std::ranges::count_if(described_.links, [&](const Described::Link& l) {
          return EndOf(l, is_src).element == element;
        });
    if (mine.empty() || (!known_[element] && links > 1 && mine.size() == 1 &&
                         mine[0]->presence == kAlways)) {
      // It is not known, and one pad is not enough for all its links.
      return Named(
          std::string(is_src ? "src" : "sink") + (links > 1 ? "_0" : ""),
          is_src);
    }
    const Passing passing = PassingAt(link, !is_src);
    for (const bool must_fit : {true, false}) {
      for (const model::PadTemplateInfo* t : mine) {
        if (must_fit && !Fits(*t, passing)) continue;
        if (t->presence == kAlways &&
            !taken_.insert({element, t->name}).second) {
          continue;
        }
        return *t;
      }
    }
    return *mine.front();
  }

  // "src_3" of an element that is not known: "src_%u".
  static model::PadTemplateInfo Named(const std::string& pad, bool is_src) {
    model::PadTemplateInfo out;
    out.is_src = is_src;
    out.name = pad;
    const std::size_t digits = pad.find_last_not_of("0123456789") + 1;
    if (digits > 0 && digits < pad.size()) {
      out.name = pad.substr(0, digits) + "%u";
      out.presence = kRequest;
    }
    return out;
  }

  // What comes through a link from above it, or what is wanted below it: the
  // caps written on the way, or the first element's that says something.
  Passing PassingAt(const Described::Link& link, bool above) const {
    const Described::Link* at = &link;
    for (std::size_t steps = 0; at && steps < described_.links.size();
         ++steps) {
      if (!at->caps.empty()) {
        return {{}, at->caps.substr(0, at->caps.find('/') + 1)};
      }
      const std::size_t element = EndOf(*at, above).element;
      Passing passing;
      bool anything = false;
      for (const model::PadTemplateInfo& t : pads_[element]) {
        if (t.is_src != above) continue;
        anything = anything || t.structures.empty();
        passing.structures.insert(passing.structures.end(),
                                  t.structures.begin(), t.structures.end());
      }
      if (anything) passing.structures.clear();
      if (!passing.structures.empty()) return passing;
      passing.kind = KindIn(described_.elements[element].factory);
      if (!passing.kind.empty()) return passing;
      const auto next = std::ranges::find_if(
          described_.links,
          [&](const auto& l) { return EndOf(l, !above).element == element; });
      at = next == described_.links.end() ? nullptr : &*next;
    }
    return {};
  }

  // Each pad's number among those of its template: the one it is named with, or
  // the next one free when the link is made.
  std::vector<int> Numbers(const std::vector<model::PadTemplateInfo>& pads,
                           bool is_src) const {
    std::map<std::pair<std::size_t, std::string>, int> next;
    std::vector<int> out;
    for (std::size_t i = 0; i < pads.size(); ++i) {
      const Described::End& end = EndOf(described_.links[i], is_src);
      int& free = next[{end.element, pads[i].name}];
      const int number = NumberOf(end.pad, pads[i].name).value_or(free);
      free = std::max(free, number + 1);
      out.push_back(number);
    }
    return out;
  }

  // How many pads of the same template have a lower number: Request pads count
  // from 0 without a gap.
  int Rank(const std::vector<int>& numbers,
           const std::vector<model::PadTemplateInfo>& pads,
           std::size_t of) const {
    int rank = 0;
    for (std::size_t i = 0; i < pads.size(); ++i) {
      if (described_.links[i].src.element == described_.links[of].src.element &&
          pads[i].name == pads[of].name && numbers[i] < numbers[of]) {
        ++rank;
      }
    }
    return rank;
  }

  const Described& described_;
  std::vector<bool> known_;  // whether templates_of knows it
  std::vector<Templates> pads_;
  std::set<std::pair<std::size_t, std::string>> taken_;  // Always pads
};

}  // namespace

std::vector<Joined> PadsJoined(const Described& described,
                               const TemplatesOf& templates_of) {
  return Joiner(described, templates_of).Join();
}

std::vector<std::size_t> FlowOrder(
    std::size_t count,
    const std::vector<std::pair<std::size_t, std::size_t>>& links) {
  std::vector<int> waits_for(count);  // links from elements not placed yet
  for (const auto& [from, to] : links) ++waits_for[to];
  std::vector<bool> placed(count);
  std::vector<std::size_t> order;
  while (order.size() < count) {
    std::size_t next = count;
    for (std::size_t i = count; i-- > 0;) {
      if (!placed[i] && (waits_for[i] == 0)) next = i;
    }
    // A cycle: any order, model::Check refuses it.
    for (std::size_t i = 0; next == count; ++i) {
      if (!placed[i]) next = i;
    }
    placed[next] = true;
    order.push_back(next);
    for (const auto& [from, to] : links) {
      if (from == next) --waits_for[to];
    }
  }
  return order;
}

void InPadOrder(std::vector<model::Plan::Link>& links,
                const std::vector<std::string>& pads) {
  std::map<model::SinkPadKey, std::vector<std::size_t>> groups;
  for (std::size_t i = 0; i < links.size(); ++i) {
    if (links[i].sink.IsRequestTemplate()) groups[links[i].sink].push_back(i);
  }
  const std::vector<model::Plan::Link> before = links;
  for (const auto& [sink, places] : groups) {
    std::vector<std::size_t> ordered = places;
    const std::string& name = sink.name;
    std::ranges::stable_sort(ordered, {}, [&](std::size_t i) {
      return NumberOf(pads[i], name).value_or(0);
    });
    for (std::size_t i = 0; i < places.size(); ++i) {
      links[places[i]] = before[ordered[i]];
    }
  }
}

model::Imported ImportedOf(const Described& described,
                           const TemplatesOf& templates_of) {
  // Caps between two elements are an element of their own, right behind the
  // one they come from, as GStreamer makes them.
  struct Node {
    const Described::Element* element = nullptr;
    const std::string* caps = nullptr;
  };
  std::vector<Node> nodes;
  std::vector<std::size_t> node_of(described.elements.size());
  std::vector<std::size_t> filter_of(described.links.size());
  for (std::size_t e = 0; e < described.elements.size(); ++e) {
    node_of[e] = nodes.size();
    nodes.push_back({&described.elements[e], nullptr});
    for (std::size_t l = 0; l < described.links.size(); ++l) {
      const Described::Link& link = described.links[l];
      if (link.src.element != e || link.caps.empty()) continue;
      filter_of[l] = nodes.size();
      nodes.push_back({nullptr, &link.caps});
    }
  }
  std::vector<std::pair<std::size_t, std::size_t>> flows;
  for (std::size_t l = 0; l < described.links.size(); ++l) {
    const Described::Link& link = described.links[l];
    std::size_t from = node_of[link.src.element];
    if (!link.caps.empty()) {
      flows.emplace_back(from, filter_of[l]);
      from = filter_of[l];
    }
    flows.emplace_back(from, node_of[link.sink.element]);
  }

  model::Imported out;
  out.native_name = "pipeline";
  model::ElementNames new_names;
  std::vector<std::string> names(nodes.size());
  const std::vector<std::size_t> order = FlowOrder(nodes.size(), flows);
  std::vector<std::size_t> rank(nodes.size());
  for (const std::size_t n : order) {
    rank[n] = out.plan.elements.size();
    model::Plan::Element& made = out.plan.elements.emplace_back();
    made.factory = nodes[n].element ? nodes[n].element->factory : "capsfilter";
    made.name = names[n] = new_names.Fresh(made.factory);
    if (!nodes[n].element) {
      made.props["caps"] = *nodes[n].caps;
      continue;
    }
    for (const auto& [name, value] : nodes[n].element->props) {
      if (!Has(name, "::")) made.props[name] = value;
    }
  }
  out.next = new_names.next();

  const std::vector<Joined> joined = PadsJoined(described, templates_of);
  std::vector<std::size_t> by_flow(described.links.size());
  for (std::size_t l = 0; l < by_flow.size(); ++l) by_flow[l] = l;
  std::ranges::stable_sort(by_flow, {}, [&](std::size_t l) {
    return std::pair{rank[node_of[described.links[l].src.element]],
                     joined[l].src.ordinal};
  });
  std::vector<std::string> sink_pads;
  std::set<std::pair<std::size_t, std::string>> written;  // pad properties
  for (const std::size_t l : by_flow) {
    const Described::Link& link = described.links[l];
    model::Plan::Link made;
    made.src = joined[l].src;
    made.src.element = names[node_of[link.src.element]];
    made.sink = joined[l].sink;
    made.sink.element = names[node_of[link.sink.element]];
    for (const auto& [name, value] :
         described.elements[link.sink.element].props) {
      const std::string pad = joined[l].sink_pad + "::";
      if (!name.starts_with(pad)) continue;
      made.sink_pad_props[name.substr(pad.size())] = value;
      written.insert({link.sink.element, name});
    }
    if (joined[l].requested) {
      ++out.plan.elements[rank[node_of[link.src.element]]]
            .request_src[made.src.template_name];
    }
    if (made.sink.IsRequestTemplate()) {
      ++out.request_sink[made.sink.element][made.sink.name];
    }
    if (!link.caps.empty()) {
      const std::string& filter = names[filter_of[l]];
      out.plan.links.push_back({made.src, {filter, "sink"}, "", {}});
      sink_pads.emplace_back("sink");
      made.src = {filter, "src", -1};
    }
    out.plan.links.push_back(std::move(made));
    sink_pads.push_back(joined[l].sink_pad);
  }
  InPadOrder(out.plan.links, sink_pads);
  for (std::size_t e = 0; e < described.elements.size(); ++e) {
    for (const auto& [name, value] : described.elements[e].props) {
      if (!Has(name, "::") || written.contains({e, name})) continue;
      out.warnings.push_back(names[node_of[e]] + ": " + name +
                             " is left out, no link goes to such a pad");
    }
  }
  return out;
}

}  // namespace gps::doc
