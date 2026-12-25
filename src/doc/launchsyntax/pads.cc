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
#include <tuple>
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

// As KindIn, of a pad: "text/" for one that takes or gives words.
std::string KindOfPad(std::string_view name) {
  return Has(name, "subtitle") || Has(name, "text") ? "text/" : KindIn(name);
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

// "audio/" of "audio/x-raw", "video/" of a single picture ("image/jpeg") too,
// "text/" of every way to write subtitles.
std::string KindOf(std::string_view media) {
  for (const std::string_view words :
       {"subpicture/", "application/x-ssa", "application/x-ass",
        "application/x-usf", "application/x-subtitle"}) {
    if (media.starts_with(words)) return "text/";
  }
  const std::string kind(media.substr(0, media.find('/') + 1));
  return kind == "image/" ? "video/" : kind;
}

// "" when they are not all of one kind.
std::string KindOf(const std::vector<model::CapsStructure>& structures) {
  std::string kind;
  for (const model::CapsStructure& s : structures) {
    const std::string one = KindOf(s.media);
    if (!kind.empty() && one != kind) return "";
    kind = one;
  }
  return kind;
}

// Whether something of a kind is among what passes, as far as it is told.
bool MayBe(const Passing& passing, const std::string& kind) {
  if (passing.structures.empty()) {
    return passing.kind.empty() || passing.kind == kind;
  }
  return std::ranges::any_of(
      passing.structures,
      [&](const model::CapsStructure& s) { return KindOf(s.media) == kind; });
}

// How far a pad is from what passes: none when both say what they are and
// agree, the most when they do not. Where one of them does not say it, or takes
// sound and picture alike, the picture is the likeliest, then the sound:
// whoever wants a file's subtitles names them.
constexpr int kNear = 0, kApart = 4;
int Distance(const model::PadTemplateInfo& pad, const Passing& passing) {
  std::string mine = KindOf(pad.structures);
  if (mine.empty()) mine = KindOfPad(pad.name);
  const std::string other =
      passing.structures.empty() ? passing.kind : KindOf(passing.structures);
  if (!pad.structures.empty() && !passing.structures.empty()) {
    if (!model::MayMeet(pad.structures, passing.structures)) return kApart;
    if (!other.empty()) return kNear;
  } else if (!mine.empty()) {
    if (!MayBe(passing, mine)) return kApart;
    if (!other.empty()) return kNear;
  }
  return mine == "video/" ? 1 : mine == "audio/" ? 2 : 3;
}

// How many words two names begin with alike: 2 of recv_rtp_sink_0 and
// recv_rtp_src_%u, none of sink_0 and src_0.
int WordsAlike(std::string_view a, std::string_view b) {
  int words = 0;
  for (std::size_t i = 0; i < std::min(a.size(), b.size()) && a[i] == b[i];
       ++i) {
    if (a[i] == '_') ++words;
  }
  return words;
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
      Use(l.src.element, srcs.back().name, l);
      sinks.push_back(Template(l, false));
      Use(l.sink.element, sinks.back().name, l);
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

  void Use(std::size_t element, const std::string& name,
           const Described::Link& link) {
    used_.insert({{element, name}, &link});
  }
  bool Used(std::size_t element, const std::string& name) const {
    return used_.contains({element, name});
  }

  // How like a pad of the element's other side that the text names: what goes
  // into rtpbin's recv_rtp_sink_0 comes out of its recv_rtp_src.
  int Likeness(const model::PadTemplateInfo& pad, std::size_t element) const {
    int most = 0;
    for (const Described::Link& l : described_.links) {
      const Described::End& other = EndOf(l, !pad.is_src);
      if (other.element != element) continue;
      most = std::max(most, WordsAlike(other.pad, pad.name));
    }
    return most;
  }

  // The template of a link's src or sink pad.
  model::PadTemplateInfo Template(const Described::Link& link,
                                  bool is_src) const {
    const std::size_t element = EndOf(link, is_src).element;
    const std::string& pad = EndOf(link, is_src).pad;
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
    // The nearest; of those that are only likely, one that no link has yet.
    return **std::ranges::min_element(
        mine, {}, [&](const model::PadTemplateInfo* t) {
          const int distance = Distance(*t, passing);
          const bool used = Used(element, t->name);
          return std::tuple(used && t->presence == kAlways, distance == kApart,
                            used && distance != kNear, distance,
                            -Likeness(*t, element));
        });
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

  // The pads a link may join on that side: the one it names or was given, else
  // those no other link has for itself.
  std::vector<const model::PadTemplateInfo*> Choices(
      const Described::Link& link, bool is_src) const {
    const auto& [element, pad] = EndOf(link, is_src);
    std::vector<const model::PadTemplateInfo*> out;
    for (const model::PadTemplateInfo& t : pads_[element]) {
      if (t.is_src != is_src) continue;
      if (!pad.empty() && model::FitsTemplate(pad, t.name)) return {&t};
      const auto [first, last] = used_.equal_range(std::pair{element, t.name});
      const bool given = std::any_of(
          first, last, [&](const auto& u) { return u.second == &link; });
      if (given) return {&t};
      if (first == last || t.presence != kAlways) out.push_back(&t);
    }
    return out;
  }

  // What comes through a link from above it, or what is wanted below it: the
  // caps written on the way, or the first element's that says something. Of
  // what is behind an element that makes something else of it (decodebin) only
  // the kind is told.
  Passing PassingAt(const Described::Link& link, bool above) const {
    const Described::Link* at = &link;
    bool made_anew = false;
    for (std::size_t steps = 0; at && steps < described_.links.size();
         ++steps) {
      if (!at->caps.empty()) return {{}, KindOf(at->caps)};
      const std::size_t element = EndOf(*at, above).element;
      Passing passing;
      bool anything = false;
      const auto choices = Choices(*at, above);
      for (const model::PadTemplateInfo* t : choices) {
        anything = anything || t->structures.empty();
        passing.structures.insert(passing.structures.end(),
                                  t->structures.begin(), t->structures.end());
      }
      if (anything) passing.structures.clear();
      if (!passing.structures.empty()) {
        return made_anew ? Passing{{}, KindOf(passing.structures)} : passing;
      }
      if (choices.size() == 1) passing.kind = KindOfPad(choices.front()->name);
      if (passing.kind.empty()) {
        passing.kind = KindIn(described_.elements[element].factory);
      }
      if (!passing.kind.empty()) return passing;
      made_anew =
          made_anew || std::ranges::any_of(pads_[element],
                                           [](const model::PadTemplateInfo& t) {
                                             return t.presence == kSometimes;
                                           });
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
  // The templates of an element that have a link, and which.
  std::multimap<std::pair<std::size_t, std::string>, const Described::Link*>
      used_;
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

std::vector<std::size_t> PadOrder(const std::vector<SinkPad>& sinks) {
  std::map<model::SinkPadKey, std::vector<std::size_t>> groups;
  std::vector<std::size_t> order;
  for (std::size_t i = 0; i < sinks.size(); ++i) {
    order.push_back(i);
    if (sinks[i].key.IsRequestTemplate()) groups[sinks[i].key].push_back(i);
  }
  for (const auto& [key, places] : groups) {
    std::vector<std::size_t> by_number = places;
    const std::string& name = key.name;
    std::ranges::stable_sort(by_number, {}, [&](std::size_t i) {
      return NumberOf(sinks[i].name, name).value_or(0);
    });
    for (std::size_t i = 0; i < places.size(); ++i) {
      order[places[i]] = by_number[i];
    }
  }
  return order;
}

std::map<std::string, std::string> PadValues(const Described::Element& element,
                                             const std::string& pad) {
  std::map<std::string, std::string> out;
  for (const auto& [name, value] : element.props) {
    const std::size_t end = name.rfind("::");
    if (end != std::string::npos && name.substr(0, end) == pad) {
      out[name.substr(end + 2)] = value;
    }
  }
  return out;
}

std::vector<std::string> LeftOut(
    const Described& described,
    const std::vector<std::set<std::string>>& linked) {
  std::vector<std::string> out;
  for (std::size_t e = 0; e < described.elements.size(); ++e) {
    for (const auto& [name, value] : described.elements[e].props) {
      const std::size_t end = name.rfind("::");
      if (end == std::string::npos || linked[e].contains(name.substr(0, end))) {
        continue;
      }
      out.push_back(name + " is left out: no link goes to that pad");
    }
  }
  return out;
}

model::Imported ImportedOf(const Described& described,
                           const TemplatesOf& templates_of) {
  const std::vector<Joined> joined = PadsJoined(described, templates_of);
  std::vector<std::pair<std::size_t, std::size_t>> flows;
  for (const Described::Link& l : described.links) {
    flows.emplace_back(l.src.element, l.sink.element);
  }
  const std::vector<std::size_t> order =
      FlowOrder(described.elements.size(), flows);

  model::Imported out;
  out.native_name = "pipeline";
  model::ElementNames new_names;
  std::vector<std::size_t> place(order.size());  // in the plan
  for (const std::size_t e : order) {
    place[e] = out.plan.elements.size();
    model::Plan::Element& made = out.plan.elements.emplace_back();
    made.factory = described.elements[e].factory;
    made.name = new_names.Fresh(made.factory);
    for (const auto& [name, value] : described.elements[e].props) {
      if (!Has(name, "::")) made.props[name] = value;
    }
  }
  out.next = new_names.next();

  std::vector<std::size_t> by_flow(joined.size());
  for (std::size_t l = 0; l < by_flow.size(); ++l) by_flow[l] = l;
  std::ranges::stable_sort(by_flow, {}, [&](std::size_t l) {
    return std::pair{place[described.links[l].src.element],
                     joined[l].src.ordinal};
  });
  std::vector<model::Plan::Link> links;
  std::vector<SinkPad> sinks;
  std::vector<std::set<std::string>> linked(described.elements.size());
  for (const std::size_t l : by_flow) {
    const Described::Link& link = described.links[l];
    const Joined& pads = joined[l];
    model::Plan::Element& src = out.plan.elements[place[link.src.element]];
    model::Plan::Link& made = links.emplace_back();
    made.src = pads.src;
    made.src.element = src.name;
    made.sink = pads.sink;
    made.sink.element = out.plan.elements[place[link.sink.element]].name;
    made.caps = link.caps;
    made.sink_pad_props =
        PadValues(described.elements[link.sink.element], pads.sink_pad);
    if (pads.requested) ++src.request_src[pads.src.template_name];
    if (made.sink.IsRequestTemplate()) {
      ++out.request_sink[made.sink.element][made.sink.name];
    }
    linked[link.sink.element].insert(pads.sink_pad);
    sinks.push_back({made.sink, pads.sink_pad});
  }
  for (const std::size_t i : PadOrder(sinks)) {
    out.plan.links.push_back(links[i]);
  }
  out.warnings = LeftOut(described, linked);
  return out;
}

}  // namespace gps::doc
