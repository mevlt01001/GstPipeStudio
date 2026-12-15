// parse.cc – see parse.h. The rules are v2's gstreamer/import/importer.cpp
// (docs/v3/step3-metrics-import.md §1.2).
// SPDX-License-Identifier: MIT
#include "gst/parse/parse.h"

#include <algorithm>
#include <map>
#include <memory>
#include <vector>

#include "doc/launchtext/launchtext.h"
#include "gst/base/gst.h"
#include "gst/value/value.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"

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

std::string nameOf(gpointer object) { return GST_OBJECT_NAME(object); }

// The objects of a list that owner guards with its lock, sorted by name.
template <class T>
std::vector<Held<T>> heldByName(gpointer owner, GList* const& list) {
  std::vector<Held<T>> out;
  GST_OBJECT_LOCK(owner);
  for (GList* i = list; i; i = i->next)
    out.emplace_back(static_cast<T*>(gst_object_ref(i->data)));
  GST_OBJECT_UNLOCK(owner);
  std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) {
    return nameOf(a.get()) < nameOf(b.get());
  });
  return out;
}
std::vector<Held<GstPad>> srcPads(GstElement* e) {
  return heldByName<GstPad>(e, e->srcpads);
}
std::vector<Held<GstPad>> sinkPads(GstElement* e) {
  return heldByName<GstPad>(e, e->sinkpads);
}

// A bin that is only its contents: what the parser makes around several
// elements, or for "( a ! b )". An element that happens to be a bin (decodebin)
// is an element.
bool isPlainBin(GstElement* e) {
  return G_OBJECT_TYPE(e) == GST_TYPE_PIPELINE ||
         G_OBJECT_TYPE(e) == GST_TYPE_BIN;
}

Elements elementsOf(GstElement* root) {
  if (isPlainBin(root))
    return heldByName<GstElement>(root, GST_BIN_CHILDREN(root));
  Elements one;
  one.emplace_back(GST_ELEMENT(gst_object_ref(root)));
  return one;
}

struct Peer {
  Held<GstPad> pad;          // null: the pad is free
  Held<GstElement> element;  // the peer's, null when it has none
};
Peer peerOf(GstPad* pad) {
  Peer peer;
  peer.pad.reset(gst_pad_get_peer(pad));
  if (peer.pad) peer.element.reset(gst_pad_get_parent_element(peer.pad.get()));
  return peer;
}

bool hasSometimesTemplate(const Held<GstElement>& element) {
  GstElementFactory* factory = gst_element_get_factory(element.get());
  const GList* templates =
      factory ? gst_element_factory_get_static_pad_templates(factory) : nullptr;
  for (; templates; templates = templates->next) {
    if (static_cast<const GstStaticPadTemplate*>(templates->data)->presence ==
        GST_PAD_SOMETIMES)
      return true;
  }
  return false;
}

// Plays the pipeline until its first error, its end or the time is up:
// decodebin and the like make their pads then.
void probe(GstElement* root, long ms, Warnings& warnings) {
  if (gst_element_set_state(root, GST_STATE_PLAYING) ==
      GST_STATE_CHANGE_FAILURE)
    warnings.push_back(
        "the short probe could not start; dynamic links may be missing");
  Held<GstBus> bus(gst_element_get_bus(root));
  if (!bus) return;  // a single element has none
  GstMessage* message = gst_bus_timed_pop_filtered(
      bus.get(), ms * GST_MSECOND,
      static_cast<GstMessageType>(GST_MESSAGE_ERROR | GST_MESSAGE_EOS));
  if (!message) return;
  if (GST_MESSAGE_TYPE(message) == GST_MESSAGE_ERROR) {
    GError* issue = nullptr;
    gst_message_parse_error(message, &issue, nullptr);
    warnings.push_back("probe stopped: " + errorText(issue, nullptr));
    g_clear_error(&issue);
  }
  gst_message_unref(message);
}

// The elements as data flows through them; of several that could come next, the
// first by name.
std::vector<GstElement*> flowOrder(const Elements& byName) {
  std::vector<GstElement*> left, out;
  for (const auto& e : byName) left.push_back(e.get());
  std::map<GstElement*, std::vector<GstElement*>> downstream;
  std::map<GstElement*, int>
      waitsFor;  // how many links into it come from elements not placed yet
  for (GstElement* e : left) {
    for (const auto& pad : srcPads(e)) {
      const Peer peer = peerOf(pad.get());
      if (std::find(left.begin(), left.end(), peer.element.get()) == left.end())
        continue;
      downstream[e].push_back(peer.element.get());
      ++waitsFor[peer.element.get()];
    }
  }
  while (!left.empty()) {
    auto next = std::find_if(left.begin(), left.end(),
                             [&](GstElement* e) { return waitsFor[e] == 0; });
    if (next == left.end())
      next = left.begin();  // a cycle: any order, model::check refuses it
    for (GstElement* e : downstream[*next]) --waitsFor[e];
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
  GstElement* element(GstElement* like) {
    Held<GstElement>& made = made_[like];
    GstElementFactory* factory = gst_element_get_factory(like);
    if (!made && factory) {
      if (GstElement* e = gst_element_factory_create(factory, nullptr))
        made.reset(GST_ELEMENT(gst_object_ref_sink(e)));
    }
    return made.get();
  }
  Held<GstPad> pad(GstElement* owner, GstPad* like,
                   model::PadPresence presence) {
    GstElement* e = element(owner);
    if (!e) return nullptr;
    return Held<GstPad>(
        presence == model::PadPresence::Request
            ? requestPad(e, nameOf(like))
            : gst_element_get_static_pad(e, nameOf(like).c_str()));
  }

 private:
  std::map<GstElement*, Held<GstElement>> made_;
};

// What the element's pads say: the links that leave it, and how many Request
// pads of each template it has.
void readPads(GstElement* e, model::Plan::Element& made,
              const std::map<GstElement*, std::string>& names, Fresh& fresh,
              model::Imported& out) {
  using model::PadPresence;
  for (const auto& pad : sinkPads(e)) {
    const PadOrigin origin = padOrigin(pad.get());
    if (origin.presence == PadPresence::Request &&
        model::isTemplateName(origin.templateName))
      ++out.requestSink[made.name][origin.templateName];
  }
  std::map<std::string, int>
      arrived;  // per template, as gst.pipeline counts them
  for (const auto& pad : srcPads(e)) {
    const PadOrigin origin = padOrigin(pad.get());
    const bool always = origin.presence == PadPresence::Always;
    const int ordinal = always ? -1 : arrived[origin.templateName]++;
    if (origin.presence == PadPresence::Request)
      ++made.requestSrc[origin.templateName];
    const Peer peer = peerOf(pad.get());
    if (!peer.pad) continue;
    const auto target = names.find(peer.element.get());
    if (target == names.end()) {
      out.warnings.push_back(made.name + "." + nameOf(pad.get()) +
                             " links outside the imported graph");
      continue;
    }
    const PadOrigin sink = padOrigin(peer.pad.get());
    const Held<GstPad> freshSink =
        fresh.pad(target->first, peer.pad.get(), sink.presence);
    out.plan.links.push_back(
        {model::srcKeyOf(made.name, nameOf(pad.get()), origin.templateName,
                         always, ordinal),
         model::sinkKeyOf(target->second, nameOf(peer.pad.get()),
                          sink.templateName, sink.presence),
         "", changedProperties(peer.pad.get(), freshSink.get())});
  }
}

}  // namespace

std::variant<model::Imported, std::string> parseLaunch(const std::string& text,
                                                       long probeMs) {
  const std::string description = doc::normalizeLaunch(text);
  if (description.empty()) return "pipeline description is empty";
  GError* error = nullptr;
  GstElement* parsed = gst_parse_launch(description.c_str(), &error);
  if (parsed) gst_object_ref_sink(parsed);
  std::unique_ptr<GstElement, EndAndUnref> root(parsed);
  if (error || !root) {  // GStreamer may return what it could build next to an
                         // error: a failure all the same
    const std::string why = errorText(error, nullptr);
    g_clear_error(&error);
    return why;
  }

  model::Imported out;
  out.nativeName = nameOf(root.get());
  Elements elements = elementsOf(root.get());
  Fresh fresh;
  std::map<GstElement*, std::map<std::string, std::string>>
      written;  // read before playing changes any
  for (const auto& e : elements)
    written[e.get()] =
        changedProperties(e.get(), fresh.element(e.get()), out.warnings);
  if (probeMs > 0 &&
      std::any_of(elements.begin(), elements.end(), hasSometimesTemplate)) {
    probe(root.get(), probeMs, out.warnings);
    elements = elementsOf(root.get());
  }

  const std::vector<GstElement*> order = flowOrder(elements);
  std::map<GstElement*, std::string> names;
  model::ElementNames newNames;
  for (GstElement* e : order) {
    GstElementFactory* factory = gst_element_get_factory(e);
    if (!factory || isPlainBin(e))
      return "the description holds a bin, ( ... ); a pipeline document has "
             "only elements";
    model::Plan::Element made;
    made.factory = nameOf(factory);
    made.name = names[e] = newNames.fresh(made.factory);
    const auto known = written.find(e);
    made.props = known != written.end()
                     ? known->second
                     : changedProperties(e, fresh.element(e), out.warnings);
    out.plan.elements.push_back(std::move(made));
  }
  for (size_t i = 0; i < order.size(); ++i)
    readPads(order[i], out.plan.elements[i], names, fresh, out);
  out.next = newNames.next();
  return out;
}

}  // namespace gps::gst
