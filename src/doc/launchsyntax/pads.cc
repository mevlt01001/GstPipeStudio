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

// The number in "sink_1" of "sink_%u"; nothing for a pad without one, with more
// than one, or with one that is not counted ("%08x").
std::optional<int> NumberOf(const std::string& pad,
                            const std::string& template_name) {
  const std::size_t slot = template_name.find('%');
  if (slot == std::string::npos ||
      template_name.find('%', slot + 1) != std::string::npos) {
    return std::nullopt;
  }
  const std::size_t kind =
      template_name.find_first_not_of("0123456789", slot + 1);
  if (kind == std::string::npos ||
      (template_name[kind] != 'u' && template_name[kind] != 'd')) {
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
  // Those of structures that go through a pad that is always there, when others
  // go through one that has to be asked for.
  std::vector<model::CapsStructure> foremost = {};

  bool TellsNothing() const { return structures.empty() && kind.empty(); }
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

std::string KindOf(const Passing& passing) {
  return passing.structures.empty() ? passing.kind : KindOf(passing.structures);
}

std::string KindOf(const model::PadTemplateInfo& pad) {
  const std::string kind = KindOf(pad.structures);
  return kind.empty() ? KindOfPad(pad.name) : kind;
}

// How far a pad is from what passes: kNear when both say what they are and
// agree, kApart when they do not, kLikely where one of them does not say it or
// takes sound and picture alike.
enum class Distance { kNear, kLikely, kApart };
Distance DistanceOf(const model::PadTemplateInfo& pad, const Passing& passing) {
  using enum Distance;
  const std::string mine = KindOf(pad);
  const std::string other = KindOf(passing);
  if (!pad.structures.empty() && !passing.structures.empty()) {
    if (!model::MayMeet(pad.structures, passing.structures)) return kApart;
    if (!other.empty()) return kNear;
  } else if (!mine.empty()) {
    if (!MayBe(passing, mine)) return kApart;
    if (!other.empty()) return kNear;
  }
  return kLikely;
}

// Which of the pads that are only likely comes first: the picture before the
// sound, then a film's second sound track. Whoever wants its subtitles names
// them. taken: another link has one of these pads.
int Likelihood(const std::string& kind, bool taken) {
  if (kind == "video/") return taken ? 6 : 1;
  if (kind == "audio/") return taken ? 3 : 2;
  return (kind == "text/" ? 5 : 4) + (taken ? 3 : 0);
}

// Pads whose name has a higher number are not counted from 0: it says what is
// in them (rtpptdemux's src_96).
constexpr int kMostCounted = 31;

// Whether a pad that comes later is known by its own name only: which of its
// template's pads it is, the name does not tell.
bool OnlyByName(const std::string& pad, const model::PadTemplateInfo& t) {
  if (pad.empty() || t.presence != kSometimes ||
      !model::IsTemplateName(t.name)) {
    return false;
  }
  return NumberOf(pad, t.name).value_or(kMostCounted + 1) > kMostCounted;
}

// "3" of "src_3"; "" for a name without a number.
std::string LastNumber(const std::string& pad) {
  return pad.substr(pad.find_last_not_of("0123456789") + 1);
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
    // The surest first, so that no other link takes their pads: those that the
    // text names, then those that fit what passes, then the likely ones.
    std::vector<Side> srcs(described_.links.size());
    std::vector<Side> sinks(described_.links.size());
    for (const auto surely : {Surely::kNamed, Surely::kNear, Surely::kLikely}) {
      for (std::size_t i = 0; i < described_.links.size(); ++i) {
        Choose(described_.links[i], true, surely, srcs[i]);
        Choose(described_.links[i], false, surely, sinks[i]);
      }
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
      const model::PadTemplateInfo& src = srcs[i].pad;
      const model::PadTemplateInfo& sink = sinks[i].pad;
      joined.requested = src.presence == kRequest;
      joined.src = model::SrcKeyOf(
          "", pad_name(l.src, src, src_numbers[i]),
          OnlyByName(l.src.pad, src) ? l.src.pad : src.name,
          src.presence == kAlways,
          joined.requested ? Rank(src_numbers, srcs, i) : src_numbers[i]);
      joined.sink_pad = pad_name(l.sink, sink, sink_numbers[i]);
      joined.sink =
          model::SinkKeyOf("", joined.sink_pad, sink.name, sink.presence);
      joined.guess = IsGuess(l, srcs, sink_numbers, i);
    }
    return out;
  }

 private:
  enum class Surely { kNamed, kNear, kLikely };
  struct Side {  // one end of a link
    model::PadTemplateInfo pad;
    bool chosen = false;
    bool near = false;  // it fits what passes, and both say what that is
  };

  void Choose(const Described::Link& link, bool is_src, Surely surely,
              Side& side) {
    if (side.chosen) return;
    if (surely == Surely::kNamed && EndOf(link, is_src).pad.empty()) return;
    side = Nearest(link, is_src);
    side.chosen = surely != Surely::kNear || side.near;
    if (side.chosen) Use(EndOf(link, is_src).element, side.pad.name, link);
  }

  // Whether another pad than the chosen one, of those that come later, may be
  // the one that is meant.
  bool IsGuess(const Described::Link& link, const std::vector<Side>& srcs,
               const std::vector<int>& sink_numbers, std::size_t of) const {
    const Side& src = srcs[of];
    if (link.src.pad.empty() ? BesideOneByName(link, srcs, of)
                             : BehindUnnumbered(link, srcs, sink_numbers, of)) {
      return true;
    }
    if (!link.src.pad.empty() || src.near || src.pad.presence != kSometimes) {
      return false;
    }
    if (!KindOf(src.pad).empty()) {
      return std::ranges::count_if(
                 pads_[link.src.element], [](const model::PadTemplateInfo& t) {
                   return t.is_src && t.presence == kSometimes;
                 }) > 1;
    }
    // It gives anything (decodebin): a film's picture comes before its sound.
    const std::string wanted = KindOf(PassingAt(link, false));
    if (Wants(link) < 2 || GoesInto(link.src.element, wanted)) return false;
    for (std::size_t i = 0; i < srcs.size(); ++i) {
      const Described::Link& other = described_.links[i];
      if (other.src.element == link.src.element &&
          srcs[i].pad.name == src.pad.name && Wants(other) == 0) {
        return false;
      }
    }
    return true;
  }

  // Whether the text says that nothing else than this kind goes into it.
  bool GoesInto(std::size_t element, const std::string& kind) const {
    bool any = false;
    for (const Described::Link& l : described_.links) {
      if (l.sink.element != element) continue;
      any = true;
      if (KindOf(PassingAt(l, true)) != kind) return false;
    }
    return any;
  }

  // What is wanted behind a link: 0 a picture, 1 anything, 2 sound, 3 words.
  int Wants(const Described::Link& link) const {
    const std::string kind = KindOf(PassingAt(link, false));
    return kind == "video/"   ? 0
           : kind == "audio/" ? 2
           : kind == "text/"  ? 3
                              : 1;
  }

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
  Side Nearest(const Described::Link& link, bool is_src) const {
    const std::size_t element = EndOf(link, is_src).element;
    const std::string& pad = EndOf(link, is_src).pad;
    std::vector<const model::PadTemplateInfo*> mine;
    for (const model::PadTemplateInfo& t : pads_[element]) {
      if (t.is_src != is_src) continue;
      if (!pad.empty() && model::FitsTemplate(pad, t.name)) return {t};
      mine.push_back(&t);
    }
    if (!pad.empty()) return {Named(pad, is_src)};
    const auto links =
        std::ranges::count_if(described_.links, [&](const Described::Link& l) {
          return EndOf(l, is_src).element == element;
        });
    if (mine.empty() || (!known_[element] && links > 1 && mine.size() == 1 &&
                         mine[0]->presence == kAlways)) {
      // It is not known, and one pad is not enough for all its links.
      return {
          Named(std::string(is_src ? "src" : "sink") + (links > 1 ? "_0" : ""),
                is_src)};
    }
    const Passing passing = PassingAt(link, !is_src);
    const auto away = [&passing](const model::PadTemplateInfo& t) {
      return !passing.foremost.empty() && !t.structures.empty() &&
             !model::MayMeet(t.structures, passing.foremost);
    };
    const model::PadTemplateInfo& nearest = **std::ranges::min_element(
        mine, {}, [&](const model::PadTemplateInfo* t) {
          const Distance distance = DistanceOf(*t, passing);
          const bool used = Used(element, t->name);
          return std::tuple(
              used && t->presence == kAlways, distance,
              distance == Distance::kLikely ? Likelihood(KindOf(*t), used) : 0,
              -Likeness(*t, element), away(*t));
        });
    return {nearest, false, DistanceOf(nearest, passing) == Distance::kNear};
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
    std::set<const Described::Link*> seen;
    return Passed(link, above, false, seen);
  }

  Passing Passed(const Described::Link& at, bool above, bool made_anew,
                 std::set<const Described::Link*>& seen) const {
    if (!seen.insert(&at).second) return {};
    if (!at.caps.empty()) return {{}, KindOf(at.caps)};
    const std::size_t element = EndOf(at, above).element;
    if (const std::string caps = FilterOf(described_.elements[element]);
        !caps.empty()) {
      return {{}, KindOf(caps)};
    }
    Passing passing;
    bool anything = false;
    const auto choices = Choices(at, above);
    for (const model::PadTemplateInfo* t : choices) {
      anything = anything || t->structures.empty();
      for (auto* into : {&passing.structures, &passing.foremost}) {
        if (into == &passing.foremost && t->presence != kAlways) continue;
        into->insert(into->end(), t->structures.begin(), t->structures.end());
      }
    }
    if (anything) passing.structures.clear();
    if (!passing.structures.empty()) {
      return made_anew ? Passing{{}, KindOf(passing.structures)} : passing;
    }
    passing.foremost.clear();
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
    for (const Described::Link* next : Onward(at, above)) {
      Passing further = Passed(*next, above, made_anew, seen);
      if (!further.TellsNothing()) return further;
    }
    return {};
  }

  // The caps that a capsfilter written as an element lets through.
  static std::string FilterOf(const Described::Element& element) {
    const auto caps = element.props.find("caps");
    return element.factory == "capsfilter" && caps != element.props.end()
               ? caps->second
               : "";
  }

  // The links on the other side of the element that a link comes to. What goes
  // into the second input of several comes out of the second output
  // (multiqueue).
  std::vector<const Described::Link*> Onward(const Described::Link& at,
                                             bool above) const {
    const std::size_t element = EndOf(at, above).element;
    std::vector<const Described::Link*> beside, onward;
    for (const Described::Link& l : described_.links) {
      if (EndOf(l, above).element == element) beside.push_back(&l);
      if (EndOf(l, !above).element == element) onward.push_back(&l);
    }
    if (beside.size() < 2 || onward.size() < 2) return onward;
    const std::string number = LastNumber(EndOf(at, above).pad);
    for (const Described::Link* l : onward) {
      if (!number.empty() && LastNumber(EndOf(*l, !above).pad) == number) {
        return {l};
      }
    }
    const auto place = static_cast<std::size_t>(std::ranges::find(beside, &at) -
                                                beside.begin());
    if (place < onward.size()) return {onward[place]};
    return onward;
  }

  // Another link asks for one of the same kind by its own name: which of the
  // two comes first only the stream tells.
  bool BesideOneByName(const Described::Link& link,
                       const std::vector<Side>& srcs, std::size_t of) const {
    for (std::size_t i = 0; i < srcs.size(); ++i) {
      const Described::End& other = described_.links[i].src;
      if (other.element == link.src.element &&
          srcs[i].pad.name == srcs[of].pad.name &&
          OnlyByName(other.pad, srcs[i].pad)) {
        return true;
      }
    }
    return false;
  }

  // A multiqueue's src_1, when the pads that come later go in without a number:
  // the stream tells which of them is the first. Not where only one of them
  // gives what is wanted behind src_1, and has that number.
  bool BehindUnnumbered(const Described::Link& link,
                        const std::vector<Side>& srcs,
                        const std::vector<int>& sink_numbers,
                        std::size_t of) const {
    const model::PadTemplateInfo& pad = srcs[of].pad;
    if (pad.presence != kSometimes) return false;
    const std::string wanted = KindOf(PassingAt(link, false));
    int late = 0, fitting = 0;
    bool fits = false;
    for (std::size_t i = 0; i < srcs.size(); ++i) {
      const Described::Link& in = described_.links[i];
      if (in.sink.element != link.src.element || !in.sink.pad.empty() ||
          srcs[i].pad.presence != kSometimes) {
        continue;
      }
      ++late;
      if (wanted.empty() || KindOf(PassingAt(in, true)) != wanted) continue;
      ++fitting;
      fits = fits || NumberOf(link.src.pad, pad.name) == sink_numbers[i];
    }
    return late > 1 && !(fits && fitting == 1);
  }

  // Each pad's number among those of its template: the one it is named with, or
  // the next one free. Pads that come later are not asked for in the text's
  // order: a number that is named further on is not free either, and where a
  // template gives anything (decodebin) the picture is the first.
  std::vector<int> Numbers(const std::vector<Side>& sides, bool is_src) const {
    using Key = std::pair<std::size_t, std::string>;
    std::map<Key, std::set<int>> named;
    std::vector<std::pair<int, std::size_t>> order;
    for (std::size_t i = 0; i < sides.size(); ++i) {
      const Described::End& end = EndOf(described_.links[i], is_src);
      const model::PadTemplateInfo& pad = sides[i].pad;
      const bool comes = pad.presence == kSometimes;
      if (const auto number = NumberOf(end.pad, pad.name); comes && number) {
        named[{end.element, pad.name}].insert(*number);
      }
      order.emplace_back(comes && is_src && KindOf(pad).empty()
                             ? Wants(described_.links[i])
                             : 0,
                         i);
    }
    std::ranges::sort(order);
    std::map<Key, int> next;
    std::vector<int> out(sides.size());
    for (const auto& [wanted, i] : order) {
      const Described::End& end = EndOf(described_.links[i], is_src);
      const model::PadTemplateInfo& pad = sides[i].pad;
      const Key key{end.element, pad.name};
      int& free = next[key];
      if (OnlyByName(end.pad, pad)) {  // gst.pipeline counts it all the same
        ++free;
        continue;
      }
      while (named[key].contains(free)) ++free;
      out[i] = NumberOf(end.pad, pad.name).value_or(free);
      if (end.pad.empty() || pad.presence != kSometimes) {
        free = std::max(free, out[i] + 1);
      }
    }
    return out;
  }

  // How many pads of the same template have a lower number: Request pads count
  // from 0 without a gap.
  int Rank(const std::vector<int>& numbers, const std::vector<Side>& srcs,
           std::size_t of) const {
    int rank = 0;
    for (std::size_t i = 0; i < srcs.size(); ++i) {
      if (described_.links[i].src.element == described_.links[of].src.element &&
          srcs[i].pad.name == srcs[of].pad.name && numbers[i] < numbers[of]) {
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
