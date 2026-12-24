// parse.cc – see parse.h.
// SPDX-License-Identifier: MIT
#include "gst/parse/parse.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "doc/launchtext/launchtext.h"
#include "gst/base/gst.h"
#include "gst/registry/registry.h"
#include "gst/standin/standin.h"
#include "gst/unseen/unseen.h"
#include "gst/value/value.h"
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

// The objects of a list that owner guards with its lock, sorted by name.
template <class T>
std::vector<Held<T>> HeldByName(gpointer owner, GList* const& list) {
  std::vector<Held<T>> out;
  GST_OBJECT_LOCK(owner);
  for (GList* i = list; i; i = i->next) {
    out.emplace_back(static_cast<T*>(gst_object_ref(i->data)));
  }
  GST_OBJECT_UNLOCK(owner);
  std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) {
    return NameOf(a.get()) < NameOf(b.get());
  });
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

Elements ElementsOf(GstElement* root) {
  if (IsPlainBin(root)) {
    return HeldByName<GstElement>(root, GST_BIN_CHILDREN(root));
  }
  Elements one;
  one.emplace_back(GST_ELEMENT(gst_object_ref(root)));
  return one;
}

struct Peer {
  Held<GstPad> pad;          // null: the pad is free
  Held<GstElement> element;  // the peer's, null when it has none
};
Peer PeerOf(GstPad* pad) {
  Peer peer;
  peer.pad.reset(gst_pad_get_peer(pad));
  if (peer.pad) peer.element.reset(gst_pad_get_parent_element(peer.pad.get()));
  return peer;
}

bool HasSometimesTemplate(const Held<GstElement>& element) {
  GstElementFactory* factory = gst_element_get_factory(element.get());
  const GList* templates =
      factory ? gst_element_factory_get_static_pad_templates(factory) : nullptr;
  for (; templates; templates = templates->next) {
    if (static_cast<const GstStaticPadTemplate*>(templates->data)->presence ==
        GST_PAD_SOMETIMES) {
      return true;
    }
  }
  return false;
}

// Plays the pipeline until its first error, its end or the time is up:
// decodebin and the like make their pads then.
void Probe(GstElement* root, std::int64_t ms, Warnings& warnings) {
  if (gst_element_set_state(root, GST_STATE_PLAYING) ==
      GST_STATE_CHANGE_FAILURE) {
    warnings.push_back(
        "the short probe could not start; dynamic links may be missing");
  }
  Held<GstBus> bus(gst_element_get_bus(root));
  if (!bus) return;  // a single element has none
  GstMessage* message = gst_bus_timed_pop_filtered(
      bus.get(), ms * GST_MSECOND,
      static_cast<GstMessageType>(GST_MESSAGE_ERROR | GST_MESSAGE_EOS));
  if (!message) return;
  if (GST_MESSAGE_TYPE(message) == GST_MESSAGE_ERROR) {
    GError* issue = nullptr;
    gst_message_parse_error(message, &issue, nullptr);
    warnings.push_back("probe stopped: " + ErrorText(issue, nullptr));
    g_clear_error(&issue);
  }
  gst_message_unref(message);
}

// The elements as data flows through them; of several that could come next, the
// first by name.
std::vector<GstElement*> FlowOrder(const Elements& by_name) {
  std::vector<GstElement*> left, out;
  for (const auto& e : by_name) left.push_back(e.get());
  std::map<GstElement*, std::vector<GstElement*>> downstream;
  std::map<GstElement*, int>
      waits_for;  // how many links into it come from elements not placed yet
  for (GstElement* e : left) {
    for (const auto& pad : SrcPads(e)) {
      const Peer peer = PeerOf(pad.get());
      if (std::find(left.begin(), left.end(), peer.element.get()) ==
          left.end()) {
        continue;
      }
      downstream[e].push_back(peer.element.get());
      ++waits_for[peer.element.get()];
    }
  }
  while (!left.empty()) {
    auto next = std::find_if(left.begin(), left.end(),
                             [&](GstElement* e) { return waits_for[e] == 0; });
    if (next == left.end()) {
      next = left.begin();  // a cycle: any order, model::check refuses it
    }
    for (GstElement* e : downstream[*next]) --waits_for[e];
    out.push_back(*next);
    left.erase(next);
  }
  return out;
}

// What an imported element or pad would be had nobody written on it: a new
// element of the same factory, and pads asked of it under the same names. The
// plan's links ask for theirs in the same order, so what depends on it (a mixer
// pad's zorder) compares equal too.
class Fresh {
 public:
  GstElement* Element(GstElement* like) {
    Held<GstElement>& made = made_[like];
    GstElementFactory* factory = gst_element_get_factory(like);
    if (!made && factory) {
      if (GstElement* e = gst_element_factory_create(factory, nullptr)) {
        made.reset(GST_ELEMENT(gst_object_ref_sink(e)));
      }
    }
    return made.get();
  }
  Held<GstPad> Pad(GstElement* owner, GstPad* like,
                   model::PadPresence presence) {
    GstElement* e = Element(owner);
    if (!e) return nullptr;
    return Held<GstPad>(
        presence == model::PadPresence::kRequest
            ? RequestPad(e, NameOf(like))
            : gst_element_get_static_pad(e, NameOf(like).c_str()));
  }

 private:
  std::map<GstElement*, Held<GstElement>> made_;
};

// What the element's pads say: the links that leave it, and how many Request
// pads of each template it has.
void ReadPads(GstElement* e, model::Plan::Element& made,
              const std::map<GstElement*, std::string>& names, Fresh& fresh,
              model::Imported& out) {
  using model::PadPresence;
  for (const auto& pad : SinkPads(e)) {
    const PadOrigin origin = pad_origin(pad.get());
    if (origin.presence == PadPresence::kRequest &&
        model::IsTemplateName(origin.template_name)) {
      ++out.request_sink[made.name][origin.template_name];
    }
  }
  std::map<std::string, int>
      arrived;  // per template, as gst.pipeline counts them
  for (const auto& pad : SrcPads(e)) {
    const PadOrigin origin = pad_origin(pad.get());
    const bool always = origin.presence == PadPresence::kAlways;
    const int ordinal = always ? -1 : arrived[origin.template_name]++;
    if (origin.presence == PadPresence::kRequest) {
      ++made.request_src[origin.template_name];
    }
    const Peer peer = PeerOf(pad.get());
    if (!peer.pad) continue;
    const auto target = names.find(peer.element.get());
    if (target == names.end()) {
      out.warnings.push_back(made.name + "." + NameOf(pad.get()) +
                             " links outside the imported graph");
      continue;
    }
    const PadOrigin sink = pad_origin(peer.pad.get());
    const Held<GstPad> fresh_sink =
        fresh.Pad(target->first, peer.pad.get(), sink.presence);
    out.plan.links.push_back(
        {model::SrcKeyOf(made.name, NameOf(pad.get()), origin.template_name,
                         always, ordinal),
         model::SinkKeyOf(target->second, NameOf(peer.pad.get()),
                          sink.template_name, sink.presence),
         "", ChangedProperties(peer.pad.get(), fresh_sink.get())});
  }
}

struct Parsed {
  std::unique_ptr<GstElement, EndAndUnref> root;
  std::string why;  // "": it is a pipeline
  std::vector<os::Absent> absent;
};

Parsed Parse(const std::string& description) {
  Parsed parsed;
  GError* error = nullptr;
  GstParseContext* context = gst_parse_context_new();
  GstElement* root = gst_parse_launch_full(description.c_str(), context,
                                           GST_PARSE_FLAG_NONE, &error);
  if (root) parsed.root.reset(GST_ELEMENT(gst_object_ref_sink(root)));
  if (gchar** missing = gst_parse_context_get_missing_elements(context)) {
    std::vector<std::string> names;
    for (gchar** name = missing; *name; ++name) names.emplace_back(*name);
    parsed.absent = NotInstalled(names);
    g_strfreev(missing);
  }
  gst_parse_context_free(context);
  // GStreamer may return what it could build next to an error: a failure all
  // the same.
  if (!parsed.absent.empty()) {
    parsed.why = os::Say(parsed.absent);
  } else if (error || !root) {
    parsed.why = ErrorText(error, nullptr);
  }
  g_clear_error(&error);
  return parsed;
}

}  // namespace

std::vector<os::Absent> NotInstalledIn(const std::string& text) {
  return Parse(doc::NormalizeLaunch(text)).absent;
}

std::variant<model::Imported, std::string> ParseLaunch(const std::string& text,
                                                       std::int64_t probe_ms) {
  const std::string description = doc::NormalizeLaunch(text);
  if (description.empty()) return "pipeline description is empty";
  StandIns stand_ins;  // both outlive the pipeline
  Unseen unseen;
  const Parsed parsed = Parse(description);
  if (!parsed.why.empty()) return parsed.why;
  GstElement* root = parsed.root.get();

  model::Imported out;
  out.native_name = NameOf(root);
  Elements elements = ElementsOf(root);
  Fresh fresh;
  std::map<GstElement*, std::map<std::string, std::string>>
      written;  // read before playing changes any
  for (const auto& e : elements) {
    written[e.get()] =
        ChangedProperties(e.get(), fresh.Element(e.get()), out.warnings);
  }
  if (probe_ms > 0 &&
      std::any_of(elements.begin(), elements.end(), HasSometimesTemplate)) {
    stand_ins.Watch(root);  // what is only imported writes nothing
    unseen.Watch(root);
    Probe(root, probe_ms, out.warnings);
    elements = ElementsOf(root);
  }

  const std::vector<GstElement*> order = FlowOrder(elements);
  std::map<GstElement*, std::string> names;
  model::ElementNames new_names;
  for (GstElement* e : order) {
    GstElementFactory* factory = gst_element_get_factory(e);
    if (!factory || IsPlainBin(e)) {
      return "the description holds a bin, ( ... ); a pipeline document has "
             "only elements";
    }
    model::Plan::Element made;
    made.factory = NameOf(factory);
    made.name = names[e] = new_names.Fresh(made.factory);
    const auto known = written.find(e);
    made.props = known != written.end()
                     ? known->second
                     : ChangedProperties(e, fresh.Element(e), out.warnings);
    out.plan.elements.push_back(std::move(made));
  }
  for (size_t i = 0; i < order.size(); ++i) {
    ReadPads(order[i], out.plan.elements[i], names, fresh, out);
  }
  out.next = new_names.next();
  return out;
}

}  // namespace gps::gst
