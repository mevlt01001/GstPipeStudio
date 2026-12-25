// parse.cc – see parse.h.
// SPDX-License-Identifier: MIT
#include "gst/parse/parse.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

#include "doc/importing/importing.h"
#include "doc/launchsyntax/launchsyntax.h"
#include "doc/launchtext/launchtext.h"
#include "gst/base/gst.h"
#include "gst/registry/registry.h"
#include "gst/standin/standin.h"
#include "gst/unseen/unseen.h"
#include "gst/value/caps.h"
#include "gst/value/value.h"
#include "model/caps/caps.h"
#include "model/catalog/catalog.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "os/packages/packages.h"

namespace gps::gst {
namespace {

struct Unref {
  void operator()(gpointer object) const { gst_object_unref(object); }
};
struct EndAndUnref {  // the parsed pipeline: a probe may have left it playing
  void operator()(GstElement* pipeline) const {
    gst_element_set_state(pipeline, GST_STATE_NULL);
    gst_object_unref(pipeline);
  }
};
template <class T>
using Held = std::unique_ptr<T, Unref>;
using Elements = std::vector<Held<GstElement>>;
using Warnings = std::vector<std::string>;

std::string NameOf(gpointer object) { return GST_OBJECT_NAME(object); }

// "src_10" comes after "src_2", as both were made.
std::pair<std::string, std::uint64_t> Numbered(const std::string& name) {
  const std::size_t digits = name.find_last_not_of("0123456789") + 1;
  return {name.substr(0, digits),
          g_ascii_strtoull(name.c_str() + digits, nullptr, 10)};
}

template <class T>
void SortByName(std::vector<Held<T>>& objects) {
  std::sort(objects.begin(), objects.end(), [](const auto& a, const auto& b) {
    return Numbered(NameOf(a.get())) < Numbered(NameOf(b.get()));
  });
}

// The objects of a list that owner guards with its lock, by their names.
template <class T>
std::vector<Held<T>> HeldByName(gpointer owner, GList* const& list) {
  std::vector<Held<T>> out;
  GST_OBJECT_LOCK(owner);
  for (GList* i = list; i; i = i->next) {
    out.emplace_back(static_cast<T*>(gst_object_ref(i->data)));
  }
  GST_OBJECT_UNLOCK(owner);
  SortByName(out);
  return out;
}
std::vector<Held<GstPad>> SrcPads(GstElement* e) {
  return HeldByName<GstPad>(e, e->srcpads);
}
std::vector<Held<GstPad>> SinkPads(GstElement* e) {
  return HeldByName<GstPad>(e, e->sinkpads);
}

// A bin that is only its contents: what the parser makes around several
// elements, or for "( a ! b )". An element that happens to be a bin (decodebin)
// is an element.
bool IsPlainBin(GstElement* e) {
  return G_OBJECT_TYPE(e) == GST_TYPE_PIPELINE ||
         G_OBJECT_TYPE(e) == GST_TYPE_BIN;
}

void AddElementsOf(GstElement* e, Elements& out) {
  if (!IsPlainBin(e)) {
    out.emplace_back(GST_ELEMENT(gst_object_ref(e)));
    return;
  }
  for (const auto& child : HeldByName<GstElement>(e, GST_BIN_CHILDREN(e))) {
    AddElementsOf(child.get(), out);
  }
}

struct Peer {
  Held<GstPad> pad;          // null: the pad is free
  Held<GstElement> element;  // the peer's, null when it has none
};
// What a pad is linked to; a plain bin's own pads are only on the way there.
Peer PeerOf(GstPad* pad) {
  Held<GstPad> at(gst::PeerOf(pad, IsPlainBin));
  Held<GstElement> owner(at ? gst_pad_get_parent_element(at.get()) : nullptr);
  return {std::move(at), std::move(owner)};
}

// The src pads as gst.pipeline counts them: those that came by themselves in
// the order they came, those that were asked for by their numbers.
std::vector<Held<GstPad>> SrcPadsAsCounted(GstElement* e) {
  std::vector<Held<GstPad>> out = SrcPads(e);
  const auto comes = [](const auto& pad) {
    return pad_origin(pad.get()).presence == model::PadPresence::kSometimes;
  };
  out.erase(std::remove_if(out.begin(), out.end(), comes), out.end());
  for (GstPad* pad : PadsOf(e, &GstElement::srcpads)) {
    Held<GstPad> held(pad);
    if (comes(held)) out.push_back(std::move(held));
  }
  return out;
}

bool HasSometimesTemplate(GstElementFactory* factory) {
  const GList* templates =
      gst_element_factory_get_static_pad_templates(factory);
  for (; templates; templates = templates->next) {
    if (static_cast<const GstStaticPadTemplate*>(templates->data)->presence ==
        GST_PAD_SOMETIMES) {
      return true;
    }
  }
  return false;
}

constexpr std::int64_t kStopPollMs = 50;  // how often a stop is looked for

// Plays the pipeline until its first error, its end, a stop or the time is up:
// decodebin and the like make their pads then.
void Probe(GstElement* root, std::int64_t ms, const std::function<bool()>& stop,
           Warnings& warnings) {
  if (gst_element_set_state(root, GST_STATE_PLAYING) ==
      GST_STATE_CHANGE_FAILURE) {
    warnings.push_back(
        "the short probe could not start; dynamic links may be missing");
  }
  Held<GstBus> bus(gst_element_get_bus(root));
  if (!bus) return;  // a single element has none
  GstMessage* message = nullptr;
  for (std::int64_t left = ms; !message && left > 0 && !(stop && stop());
       left -= kStopPollMs) {
    message = gst_bus_timed_pop_filtered(
        bus.get(), std::min(left, kStopPollMs) * GST_MSECOND,
        static_cast<GstMessageType>(GST_MESSAGE_ERROR | GST_MESSAGE_EOS));
  }
  if (!message) return;
  if (GST_MESSAGE_TYPE(message) == GST_MESSAGE_ERROR) {
    GError* issue = nullptr;
    gst_message_parse_error(message, &issue, nullptr);
    warnings.push_back("probe stopped: " + ErrorText(issue, nullptr));
    g_clear_error(&issue);
  }
  gst_message_unref(message);
}

// What an imported pad would be had nobody written on it: pads asked of a new
// element of the same factory, under the same names and in the order the plan
// asks for them, so that what depends on it (a mixer pad's zorder) compares
// equal too.
class Fresh {
 public:
  Held<GstPad> Pad(GstElement* owner, GstPad* like,
                   model::PadPresence presence) {
    Held<GstElement>& made = made_[owner];
    if (!made) {
      if (GstElement* e = gst_element_factory_create(
              gst_element_get_factory(owner), nullptr)) {
        made.reset(GST_ELEMENT(gst_object_ref_sink(e)));
      }
    }
    if (!made) return nullptr;
    return Held<GstPad>(
        presence == model::PadPresence::kRequest
            ? RequestPad(made.get(), NameOf(like))
            : gst_element_get_static_pad(made.get(), NameOf(like).c_str()));
  }

 private:
  std::map<GstElement*, Held<GstElement>> made_;
};

std::vector<model::PadTemplateInfo> TemplatesOf(const std::string& factory) {
  const auto info = Factory(factory);
  const auto* known = std::get_if<model::FactoryInfo>(&info);
  return known ? known->pad_templates : std::vector<model::PadTemplateInfo>{};
}

std::string NormalCaps(const std::string& text) {
  const auto read = ParseCaps(text);
  const auto* caps = std::get_if<model::ParsedCaps>(&read);
  return caps ? caps->text : text;
}

// What GStreamer built, beside the text it was built from.
class Built {
 public:
  Built(GstElement* root, const doc::Described& described)
      : root_(root), described_(described) {
    Look();
  }

  void Played() {
    played_ = true;
    Look();
  }

  model::Imported Read() {
    model::Imported out;
    out.native_name = NameOf(root_);
    FindLinks();
    AddLateLinks();
    out.warnings = std::move(warnings_);

    std::vector<std::pair<std::size_t, std::size_t>> flows;
    for (const Link& l : links_) flows.emplace_back(l.from, l.to);
    const std::vector<std::size_t> order = doc::FlowOrder(all_.size(), flows);
    model::ElementNames new_names;
    std::vector<std::size_t> place(all_.size());  // in the plan
    for (const std::size_t i : order) {
      place[i] = out.plan.elements.size();
      GstElement* e = all_[i].element.get();
      const std::string factory = NameOf(gst_element_get_factory(e));
      out.plan.elements.push_back(
          {new_names.Fresh(factory), factory, values_[e], {}});
      for (const auto& pad : SinkPads(e)) {
        const PadOrigin origin = pad_origin(pad.get());
        if (origin.presence == model::PadPresence::kRequest &&
            model::IsTemplateName(origin.template_name)) {
          ++out.request_sink[out.plan.elements.back().name]
                            [origin.template_name];
        }
      }
      for (const auto& pad : SrcPads(e)) {
        const PadOrigin origin = pad_origin(pad.get());
        if (origin.presence == model::PadPresence::kRequest) {
          ++out.plan.elements.back().request_src[origin.template_name];
        }
      }
    }
    out.next = new_names.next();

    std::stable_sort(links_.begin(), links_.end(),
                     [&](const Link& a, const Link& b) {
                       return place[a.from] < place[b.from];
                     });
    std::vector<doc::SinkPad> sinks;
    for (Link& l : links_) {
      l.src.element = out.plan.elements[place[l.from]].name;
      l.sink.key.element = out.plan.elements[place[l.to]].name;
      sinks.push_back(l.sink);
      if (!l.pad && l.sink.key.IsRequestTemplate()) {
        ++out.request_sink[l.sink.key.element][l.sink.key.name];
      }
    }
    const std::vector<std::size_t> written = doc::PadOrder(sinks);
    Fresh fresh;
    std::vector<std::set<std::string>> linked(described_.elements.size());
    for (const std::size_t i : written) {
      const Link& l = links_[i];
      const std::optional<std::size_t>& text = all_[l.to].text;
      if (text) linked[*text].insert(l.sink.name);
      out.plan.links.push_back(
          {l.src, l.sink.key, l.caps, PadProps(l, fresh, out.warnings)});
    }
    CountPairs(order, written, FiltersGone(out, place));
    for (std::size_t i = 0; i < written.size(); ++i) {
      out.plan.links[i].src.ordinal = links_[written[i]].src.ordinal;
    }
    const std::vector<std::string> left_out = doc::LeftOut(described_, linked);
    out.warnings.insert(out.warnings.end(), left_out.begin(), left_out.end());
    return out;
  }

 private:
  struct One {  // an element
    Held<GstElement> element;
    // Which of described_ it is; none for the filter that GStreamer makes of
    // the caps on a link.
    std::optional<std::size_t> text;
  };
  struct Link {
    std::size_t from = 0, to = 0;  // of all_
    model::SrcPadKey src;
    doc::SinkPad sink;
    std::string caps = {};
    Held<GstPad> pad = nullptr;  // the sink pad; null: not linked yet
    std::string src_name = {};   // "src_1"
    bool src_comes = false;      // while it plays, or with a sink pad
    bool src_known = true, sink_known = true;  // by name, not by a guess
  };

  // Again when it has played: it can have more elements and pads then. What was
  // written on those it had is known from before, playing can change it.
  void Look() {
    Match();
    for (const One& one : all_) ReadValues(one);
  }

  // The elements in the text's order. One with a name is known by it; the
  // others of a factory were numbered as they stand in the text, the filters
  // that GStreamer added last.
  void Match() {
    all_.clear();
    Elements elements;
    AddElementsOf(root_, elements);
    SortByName(elements);
    std::map<std::string, std::size_t> by_name;
    std::map<std::string, std::vector<std::size_t>> by_factory;
    for (std::size_t i = 0; i < described_.elements.size(); ++i) {
      const doc::Described::Element& e = described_.elements[i];
      if (e.name.empty()) {
        by_factory[e.factory].push_back(i);
      } else {
        by_name[e.name] = i;
      }
    }
    std::map<std::string, std::size_t> seen;  // of each factory, without a name
    for (auto& e : elements) {
      std::optional<std::size_t> text;
      const std::string factory = NameOf(gst_element_get_factory(e.get()));
      if (const auto named = by_name.find(NameOf(e.get()));
          named != by_name.end()) {
        text = named->second;
      } else if (const std::size_t n = seen[factory]++;
                 n < by_factory[factory].size()) {
        text = by_factory[factory][n];
      }
      all_.push_back({std::move(e), text});
    }
    // A filter stands behind the element it takes its data from.
    const auto place = [this](const One& one) {
      if (one.text) return std::pair{*one.text, std::string()};
      for (const auto& pad : SinkPads(one.element.get())) {
        const Peer peer = PeerOf(pad.get());
        const auto from =
            std::find_if(all_.begin(), all_.end(), [&](const One& o) {
              return o.element.get() == peer.element.get();
            });
        if (from != all_.end() && from->text) {
          return std::pair{*from->text, NameOf(one.element.get())};
        }
      }
      return std::pair{described_.elements.size(), NameOf(one.element.get())};
    };
    std::vector<std::pair<std::size_t, std::string>> places;
    for (const One& one : all_) places.push_back(place(one));
    std::vector<std::size_t> order(all_.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
      return places[a] < places[b];
    });
    std::vector<One> sorted;
    for (const std::size_t i : order) sorted.push_back(std::move(all_[i]));
    all_ = std::move(sorted);
  }

  void ReadValues(const One& one) {
    GstElement* e = one.element.get();
    if (values_.contains(e)) return;
    std::map<std::string, std::string> written;
    if (one.text) {
      for (const auto& [name, value] : described_.elements[*one.text].props) {
        if (name.find("::") == std::string::npos) written[name] = value;
      }
    } else {
      written["caps"] = "";
    }
    values_[e] = WrittenProperties(G_OBJECT(e), written, warnings_);
  }

  void FindLinks() {
    for (std::size_t from = 0; from < all_.size(); ++from) {
      std::map<std::string, int>
          arrived;  // per template, as gst.pipeline counts them
      for (const auto& pad : SrcPadsAsCounted(all_[from].element.get())) {
        const PadOrigin origin = pad_origin(pad.get());
        const bool always = origin.presence == model::PadPresence::kAlways;
        const int ordinal = always ? -1 : arrived[origin.template_name]++;
        Peer peer = PeerOf(pad.get());
        const auto to =
            std::find_if(all_.begin(), all_.end(), [&](const One& o) {
              return peer.element && o.element.get() == peer.element.get();
            });
        if (to == all_.end()) continue;  // the pad is free
        const PadOrigin sink = pad_origin(peer.pad.get());
        const std::string sink_name = NameOf(peer.pad.get());
        links_.push_back(
            {from,
             static_cast<std::size_t>(to - all_.begin()),
             model::SrcKeyOf("", NameOf(pad.get()), origin.template_name,
                             always, ordinal),
             {model::SinkKeyOf("", sink_name, sink.template_name,
                               sink.presence),
              sink_name},
             "",
             std::move(peer.pad),
             NameOf(pad.get()),
             origin.presence == model::PadPresence::kSometimes});
      }
    }
  }

  struct There {  // a link that GStreamer made
    std::size_t from = 0, to = 0;
    std::string src, sink;
  };
  // Those of the text's links that are among them: by the names of their pads,
  // then those that name none, then whatever joins the same two elements.
  std::set<std::size_t> Made(
      std::vector<There> there,
      const std::map<std::size_t, std::size_t>& place) const {
    std::set<std::size_t> made;
    for (const int look : {0, 1, 2}) {
      for (std::size_t i = 0; i < described_.links.size(); ++i) {
        const doc::Described::End& src = described_.links[i].src;
        const doc::Described::End& sink = described_.links[i].sink;
        const auto from = place.find(src.element);
        const auto to = place.find(sink.element);
        if (made.contains(i) || from == place.end() || to == place.end() ||
            (look == 0 && src.pad.empty() && sink.pad.empty())) {
          continue;
        }
        const auto found = std::ranges::find_if(there, [&](const There& t) {
          return t.from == from->second && t.to == to->second &&
                 (look == 2 || ((src.pad.empty() || src.pad == t.src) &&
                                (sink.pad.empty() || sink.pad == t.sink)));
        });
        if (found == there.end()) continue;
        there.erase(found);
        made.insert(i);
      }
    }
    return made;
  }

  // A camera's pads come when it plays, and it may not be there now: the links
  // from them are the text's.
  void AddLateLinks() {
    std::map<std::size_t, std::size_t> place;  // of described_, in all_
    for (std::size_t i = 0; i < all_.size(); ++i) {
      if (all_[i].text) place[*all_[i].text] = i;
    }
    std::vector<There> there;
    std::set<std::tuple<std::size_t, std::string, int>> used;
    for (const Link& l : links_) {
      used.insert({l.from, l.src.template_name, l.src.ordinal});
      if (!all_[l.from].text) continue;
      const Link* last = &l;
      for (const Link& next : links_) {  // through the filter of its caps
        if (!all_[l.to].text && next.from == l.to) last = &next;
      }
      there.push_back({l.from, last->to, l.src_name, last->sink.name});
    }
    const std::set<std::size_t> made = Made(there, place);
    std::vector<doc::Joined> joined;
    for (std::size_t i = 0; i < described_.links.size(); ++i) {
      const doc::Described::Link& text = described_.links[i];
      const auto from = place.find(text.src.element);
      const auto to = place.find(text.sink.element);
      if (from == place.end() || to == place.end() || made.contains(i)) {
        continue;
      }
      if (joined.empty()) joined = PadsJoined(described_, TemplatesOf);
      Link late{from->second,
                to->second,
                joined[i].src,
                {joined[i].sink, joined[i].sink_pad},
                "",
                nullptr,
                text.src.pad,
                joined[i].src.ordinal >= 0 && !joined[i].requested,
                !text.src.pad.empty() || joined[i].src.ordinal < 0,
                !text.sink.pad.empty()};
      while (late.src.ordinal >= 0 &&
             !used.insert({late.from, late.src.template_name, late.src.ordinal})
                  .second) {
        ++late.src.ordinal;
      }
      if (!text.caps.empty()) late.caps = NormalCaps(text.caps);
      if (joined[i].guess) {
        const std::string guess =
            "which pad of " + described_.elements[text.src.element].factory +
            " goes to " + described_.elements[text.sink.element].factory +
            " is a guess" +
            (played_ ? ": it did not come while the command was played"
                     : ". --probe-ms 1000 plays the command shortly to find "
                       "out");
        if (std::find(warnings_.begin(), warnings_.end(), guess) ==
            warnings_.end()) {
          warnings_.push_back(guess);
        }
      }
      links_.push_back(std::move(late));
    }
  }

  // The caps filters that the document will not have: the pipeline links what
  // is before them with what is behind them.
  static std::set<std::size_t> FiltersGone(
      const model::Imported& imported, const std::vector<std::size_t>& place) {
    std::set<std::string> stay;
    for (const model::Plan::Element& e : doc::Folded(imported).plan.elements) {
      stay.insert(e.name);
    }
    std::set<std::size_t> gone;
    for (std::size_t i = 0; i < place.size(); ++i) {
      if (!stay.contains(imported.plan.elements[place[i]].name)) gone.insert(i);
    }
    return gone;
  }

  // A multiqueue's src_1 comes with its sink_1. The pipeline makes them anew
  // and counts them in the order in which it asks for the sink pads
  // (gst.pipeline's Build): what is always there asks first, element by
  // element, then what is requested, then, as the links are written, what comes
  // later. What comes with a sink pad asks at once. Where a name is only
  // guessed so far the text's numbers stay.
  void CountPairs(const std::vector<std::size_t>& elements,
                  const std::vector<std::size_t>& written,
                  const std::set<std::size_t>& filters_gone) {
    using Pad = std::pair<std::size_t, std::string>;  // of an element
    std::map<Pad, Link*> by_src;
    std::map<std::size_t, Link*> into_filter, out_of_filter;
    std::set<std::size_t> guessed;
    for (Link& l : links_) {
      by_src[{l.from, l.src_name}] = &l;
      if (!l.src_known) guessed.insert(l.from);
      if (!l.sink_known) guessed.insert(l.to);
      if (filters_gone.contains(l.to)) into_filter[l.to] = &l;
      if (filters_gone.contains(l.from)) out_of_filter[l.from] = &l;
    }
    std::map<Pad, int> asked;  // so far, of a template
    std::set<const Link*> done;
    std::map<const Link*, int> places;
    const auto ask = [&](Link* l) {
      while (true) {
        if (filters_gone.contains(l->to)) l = out_of_filter.at(l->to);
        if (!l->sink.key.IsRequestTemplate() || !done.insert(l).second) return;
        const int place = asked[{l->to, l->sink.key.name}]++;
        const auto pair = by_src.find({l->to, SrcOf(l->sink.name)});
        if (pair == by_src.end() || !pair->second->src_comes) return;
        l = pair->second;
        places[l] = place;
      }
    };
    for (const std::size_t i : elements) {
      if (filters_gone.contains(i)) continue;
      for (GstPad* pad : PadsOf(all_[i].element.get(), &GstElement::srcpads)) {
        const Held<GstPad> held(pad);
        if (pad_origin(pad).presence != model::PadPresence::kAlways) continue;
        const auto link = by_src.find({i, NameOf(pad)});
        if (link != by_src.end()) ask(link->second);
      }
    }
    for (const std::size_t i : elements) {
      std::map<std::pair<std::string, int>, Link*> requested;
      for (const auto& [pad, link] : by_src) {
        if (pad.first == i && link->src.ordinal >= 0 && !link->src_comes) {
          requested[{link->src.template_name, link->src.ordinal}] = link;
        }
      }
      for (const auto& [pad, link] : requested) ask(link);
    }
    for (const std::size_t i : written) {
      Link* l = &links_[i];
      if (filters_gone.contains(l->to)) continue;  // told by the next link
      if (filters_gone.contains(l->from)) l = into_filter.at(l->from);
      if (l->src_comes) ask(l);
    }
    for (const Link& l : links_) {
      if (l.src_comes && !places.contains(&l)) guessed.insert(l.from);
    }
    for (Link& l : links_) {
      const auto place = places.find(&l);
      if (place != places.end() && !guessed.contains(l.from)) {
        l.src.ordinal = place->second;
      }
    }
  }

  // "src_1" of "sink_1".
  static std::string SrcOf(std::string sink) {
    const std::size_t at = sink.find("sink");
    return at == std::string::npos ? "" : sink.replace(at, 4, "src");
  }

  std::map<std::string, std::string> PadProps(const Link& l, Fresh& fresh,
                                              Warnings& warnings) const {
    const One& owner = all_[l.to];
    std::map<std::string, std::string> written;
    if (owner.text) {
      written = PadValues(described_.elements[*owner.text], l.sink.name);
    }
    if (!l.pad) return written;
    std::map<std::string, std::string> out;
    if (const Held<GstPad> same = fresh.Pad(owner.element.get(), l.pad.get(),
                                            pad_origin(l.pad.get()).presence)) {
      out = ChangedProperties(l.pad.get(), same.get());
    }
    out.merge(WrittenProperties(G_OBJECT(l.pad.get()), written, warnings));
    return out;
  }

  GstElement* root_;
  const doc::Described& described_;
  std::vector<One> all_;
  std::map<GstElement*, std::map<std::string, std::string>> values_;
  std::vector<Link> links_;
  Warnings warnings_;
  bool played_ = false;
};

// The plan from the text alone, and why GStreamer made none of it.
model::Imported FromText(const doc::Described& described,
                         const std::string& why) {
  model::Imported out = ImportedOf(described, TemplatesOf);
  for (model::Plan::Link& l : out.plan.links) {
    if (!l.caps.empty()) l.caps = NormalCaps(l.caps);
  }
  out.as_written = true;
  out.warnings.insert(out.warnings.begin(), why);
  return out;
}

}  // namespace

std::variant<model::Imported, std::string> ParseLaunch(
    const std::string& text, std::int64_t probe_ms,
    const std::function<bool()>& stop) {
  const std::string description = doc::NormalizeLaunch(text);
  if (description.empty()) return "pipeline description is empty";
  const auto read = doc::ReadLaunch(description);
  if (const auto* wrong = std::get_if<doc::LaunchMistake>(&read)) {
    return wrong->text;
  }
  const auto& described = std::get<doc::Described>(read);
  std::vector<std::string> not_installed;
  bool late_pads = false;
  for (const doc::Described::Element& e : described.elements) {
    const Held<GstElementFactory> factory(
        gst_element_factory_find(e.factory.c_str()));
    if (!factory) {
      if (std::find(not_installed.begin(), not_installed.end(), e.factory) ==
          not_installed.end()) {
        not_installed.push_back(e.factory);
      }
    } else {
      late_pads = late_pads || HasSometimesTemplate(factory.get());
    }
  }
  if (!not_installed.empty()) {
    model::Imported out =
        FromText(described, os::Say(NotInstalled(not_installed)));
    out.not_installed = std::move(not_installed);
    return out;
  }

  StandIns stand_ins;  // both outlive the pipeline
  Unseen unseen;
  GError* error = nullptr;
  GstElement* parsed = gst_parse_launch(description.c_str(), &error);
  if (parsed) gst_object_ref_sink(parsed);
  std::unique_ptr<GstElement, EndAndUnref> root(parsed);
  if (error || !root) {  // GStreamer may return what it could build next to an
                         // error: a failure all the same
    const bool link =
        g_error_matches(error, GST_PARSE_ERROR, GST_PARSE_ERROR_LINK) != 0;
    const std::string why = ErrorText(error, nullptr);
    g_clear_error(&error);
    if (!link) return why;
    // A check tells at its place what is wrong with a link, and what helps.
    return FromText(described, "GStreamer refuses it: " + why +
                                   ". A check says what would help.");
  }
  Built built(root.get(), described);
  Warnings warnings;
  if (probe_ms > 0 && late_pads) {
    stand_ins.Watch(root.get());  // what is only imported writes nothing
    unseen.Watch(root.get());
    Probe(root.get(), probe_ms, stop, warnings);
    built.Played();
  }
  model::Imported out = built.Read();
  out.warnings.insert(out.warnings.begin(), warnings.begin(), warnings.end());
  return out;
}

}  // namespace gps::gst
