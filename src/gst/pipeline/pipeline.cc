// pipeline.cc – see pipeline.h.
// SPDX-License-Identifier: MIT
#include "gst/pipeline/pipeline.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "gst/base/gst.h"
#include "gst/base/log.h"
#include "gst/mismatch/mismatch.h"
#include "gst/pipeline/frames.h"
#include "gst/pipeline/inbin.h"
#include "gst/pipeline/meter.h"
#include "gst/registry/registry.h"
#include "gst/value/value.h"
#include "model/meter/meter.h"
#include "model/mismatch/mismatch.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "os/packages/packages.h"

namespace gps::gst {
namespace {

using model::SinkPadKey;
using model::SrcPadKey;

// The temporary end of a free src pad names its three factories and two pads:
// core plumbing, the one exception to "the engine knows no element by name".
const char* const kQueueFactory = "queue";
const char* const kTypefindFactory = "typefind";
const char* const kFakesinkFactory = "fakesink";
const char* const kEndSinkPad = "sink";  // of the queue and of the fakesink

std::string CapsText(const GstCaps* caps) {
  return caps ? Take(gst_caps_to_string(caps)) : "";
}

std::string Cut(const std::string& text, size_t length = 160) {
  return text.size() <= length ? text : text.substr(0, length) + "...";
}

// Those that this computer has.
std::vector<std::string> Installed(const std::vector<std::string>& factories) {
  std::vector<std::string> out;
  for (const std::string& name : factories) {
    if (GstElementFactory* known = gst_element_factory_find(name.c_str())) {
      out.push_back(name);
      gst_object_unref(known);
    }
  }
  return out;
}

struct Why {
  std::string reason;
  std::vector<std::string> between = {};
  bool before_caps = false;
};

// Why GStreamer refused a link, from the pads' own caps; GStreamer only answers
// yes or no. filter: the caps written on the link, or null. owner: the plan's
// element a pad belongs to.
Why WhyRefused(const std::string& giver, GstPad* src, GstPad* sink,
               GstCaps* filter,
               const std::function<std::string(GstPad*)>& owner) {
  if (gst_pad_is_linked(sink)) return {"the sink pad is already linked"};
  GstCaps* made = gst_pad_query_caps(src, nullptr);
  GstCaps* given =
      filter ? gst_caps_intersect(made, filter) : gst_caps_ref(made);
  GstCaps* taken = gst_pad_query_caps(sink, nullptr);
  model::Mismatch m;
  std::string taker;
  if (gst_caps_is_empty(given)) {  // the link asks for what src cannot make
    m = model::MismatchOf(Structures(made), Structures(filter));
  } else if (!gst_caps_can_intersect(given, taken)) {
    const BadLink bad = WhoRefuses(src, sink, given);
    m = model::MismatchOf(bad.given, bad.asked);
    taker = owner(bad.sink.get());
  }
  gst_caps_unref(made);
  gst_caps_unref(given);
  gst_caps_unref(taken);
  if (m.given.empty()) return {"GStreamer refused the link"};
  m.between = Installed(m.between);
  return {model::Sentence(m, giver, taker, filter != nullptr), m.between,
          taker.empty()};
}

// The element's pads of one direction now; each is a reference of the caller's.
std::vector<GstPad*> PadsOf(GstElement* element,
                            GList* GstElement::* direction) {
  std::vector<GstPad*> out;
  GST_OBJECT_LOCK(element);
  for (GList* l = element->*direction; l; l = l->next) {
    out.push_back(GST_PAD(gst_object_ref(l->data)));
  }
  GST_OBJECT_UNLOCK(element);
  return out;
}

bool Comes(GstPadPresence how, GstElement* element,
           const std::string& template_name) {
  GstPadTemplate* t =
      element ? gst_element_class_get_pad_template(
                    GST_ELEMENT_GET_CLASS(element), template_name.c_str())
              : nullptr;
  return t && GST_PAD_TEMPLATE_PRESENCE(t) == how;
}

// A Request pad by its template; elements that refuse the bare template
// (nvstreammux) get sink_0, sink_1, ...
GstPad* RequestPadOrNumbered(GstElement* element,
                             const std::string& template_name,
                             const LogFn& say) {
  if (GstPad* pad = RequestPad(element, template_name)) return pad;
  for (unsigned n = 0; n < 64; ++n) {
    const std::string numbered = model::ExpandSlot(template_name, n);
    if (numbered.empty()) return nullptr;
    if (GstPad* existing =
            gst_element_get_static_pad(element, numbered.c_str())) {
      gst_object_unref(existing);
      continue;
    }
    if (GstPad* pad = RequestPad(element, numbered)) {
      if (say) {
        say("request: '" + template_name + "' was not accepted, asked for '" +
            numbered + "'");
      }
      return pad;
    }
  }
  return nullptr;
}

}  // namespace

namespace {

constexpr std::string_view kAppSrc = "GstAppSrc";

// Whether an EOS has yet to go through a source's pad. None goes through one
// that is read (filesrc's, by a demuxer): the reader is told that nothing more
// comes.
bool Open(GstPad* pad) {
  return gst_pad_is_linked(pad) && GST_PAD_MODE(pad) != GST_PAD_MODE_PULL &&
         !GST_PAD_IS_EOS(pad);
}

gboolean NotEnded(GstElement*, GstPad* pad, gpointer all_ended) {
  if (Open(pad)) *static_cast<bool*>(all_ended) = false;
  return TRUE;
}

// Only the loop that pushes a source's buffers can stand between taking an EOS
// and giving it on.
gboolean GivesOn(GstElement*, GstPad* pad, gpointer one_does) {
  if (Open(pad) && gst_pad_get_task_state(pad) == GST_TASK_STARTED) {
    *static_cast<bool*>(one_does) = true;
  }
  return TRUE;
}

bool HasProperty(GstElement* element, const char* name) {
  return g_object_class_find_property(G_OBJECT_GET_CLASS(element), name) !=
         nullptr;
}

// Something came into it, and nothing more does.
bool InputsEnded(GstElement* element) {
  bool any = false, all = true;
  for (GstPad* pad : PadsOf(element, &GstElement::sinkpads)) {
    any = any || GST_PAD_IS_EOS(pad);
    all = all && !Open(pad);
    gst_object_unref(pad);
  }
  return any && all;
}

// What a pad gave last.
struct Given {
  GstBuffer* last = nullptr;
};

// An element that gives one picture again and again (imagefreeze) would go on
// for ever: its input ended long ago. It hears that nobody wants more, and ends
// as if the element behind it had said so.
GstPadProbeReturn EndRepeats(GstPad* pad, GstPadProbeInfo* info,
                             gpointer given) {
  GstBuffer*& last = static_cast<Given*>(given)->last;
  GstBuffer* now = GST_PAD_PROBE_INFO_BUFFER(info);
  const bool again =
      last && gst_buffer_n_memory(last) > 0 && gst_buffer_n_memory(now) > 0 &&
      gst_buffer_peek_memory(last, 0) == gst_buffer_peek_memory(now, 0);
  gst_buffer_replace(&last, now);
  if (!again || gst_pad_get_task_state(pad) != GST_TASK_STARTED) {
    return GST_PAD_PROBE_OK;
  }
  GstElement* element = gst_pad_get_parent_element(pad);
  const bool ended = element && InputsEnded(element);
  if (element) gst_object_unref(element);
  if (!ended) return GST_PAD_PROBE_OK;
  // A pad that has given an EOS answers the next buffer so. (What the probe
  // itself would answer is not looked at: measured with GStreamer 1.20.3.)
  gst_pad_push_event(pad, gst_event_new_eos());
  return GST_PAD_PROBE_DROP;
}

gboolean HasGiven(GstElement*, GstPad* pad, gpointer given) {
  // It is told right before the first buffer.
  GstEvent* segment = gst_pad_get_sticky_event(pad, GST_EVENT_SEGMENT, 0);
  if (!segment) return TRUE;
  gst_event_unref(segment);
  *static_cast<bool*>(given) = true;
  return FALSE;
}

// These are for gst_iterator_foreach: one element, at any depth. Not only a
// source: one that is read tells no segment, the reader behind it does.
void AddBegun(const GValue* item, gpointer begun) {
  gst_element_foreach_src_pad(GST_ELEMENT(g_value_get_object(item)), HasGiven,
                              begun);
}

// Whether a source has given something. One that is read does not tell.
bool HasBegun(GstElement* source) {
  bool begun = false;
  gst_element_foreach_src_pad(source, HasGiven, &begun);
  for (GstPad* pad : PadsOf(source, &GstElement::srcpads)) {
    begun = begun || GST_PAD_MODE(pad) == GST_PAD_MODE_PULL;
    gst_object_unref(pad);
  }
  return begun;
}

// A queue may hold the same picture twice, and gives no more than it got.
void WatchRepeats(const GValue* item, gpointer) {
  auto* element = GST_ELEMENT(g_value_get_object(item));
  if (GST_IS_BIN(element) || HasProperty(element, "max-size-buffers")) return;
  if (GST_OBJECT_FLAG_IS_SET(element, GST_ELEMENT_FLAG_SOURCE)) return;
  for (GstPad* pad : PadsOf(element, &GstElement::srcpads)) {
    gst_pad_add_probe(pad, GST_PAD_PROBE_TYPE_BUFFER, EndRepeats, new Given,
                      [](gpointer data) {
                        auto* given = static_cast<Given*>(data);
                        gst_buffer_replace(&given->last, nullptr);
                        delete given;
                      });
    gst_object_unref(pad);
  }
}

// A sink that waits for its place in time lets go.
void EndSink(const GValue* item, gpointer) {
  auto* element = GST_ELEMENT(g_value_get_object(item));
  if (!GST_IS_BIN(element) &&
      GST_OBJECT_FLAG_IS_SET(element, GST_ELEMENT_FLAG_SINK)) {
    gst_element_set_state(element, GST_STATE_NULL);
  }
}

// A bin's own pads are those of what is in it.
bool IsSource(GstElement* element) {
  return !GST_IS_BIN(element) &&
         GST_OBJECT_FLAG_IS_SET(element, GST_ELEMENT_FLAG_SOURCE);
}

// An appsrc is left out: it queues its EOS among its buffers.
void AddGivesOn(const GValue* item, gpointer one_does) {
  auto* element = GST_ELEMENT(g_value_get_object(item));
  if (IsSource(element) && G_OBJECT_TYPE_NAME(element) != kAppSrc) {
    gst_element_foreach_src_pad(element, GivesOn, one_does);
  }
}

// Whether a sink's part is worth waiting for: it takes what comes as fast as it
// can, or writes a file. One that shows or plays it in time has nothing to
// finish.
bool Finishes(GstElement* sink) {
  if (HasProperty(sink, "location") || !HasProperty(sink, "sync")) return true;
  gboolean in_time = FALSE;
  g_object_get(sink, "sync", &in_time, nullptr);
  return in_time == FALSE;
}

// For gst_iterator_foreach: a sink that has yet to get its end.
void AddUnended(const GValue* item, gpointer one_is) {
  auto* element = GST_ELEMENT(g_value_get_object(item));
  if (GST_IS_BIN(element) ||
      !GST_OBJECT_FLAG_IS_SET(element, GST_ELEMENT_FLAG_SINK)) {
    return;
  }
  bool ended = true;
  gst_element_foreach_sink_pad(element, NotEnded, &ended);
  if (!ended) *static_cast<bool*>(one_is) = true;
}

bool Unended(GstElement* sink) {
  if (GST_IS_BIN(sink)) {
    bool one_is = false;
    GstIterator* all = gst_bin_iterate_recurse(GST_BIN(sink));
    gst_iterator_foreach(all, AddUnended, &one_is);
    gst_iterator_free(all);
    return one_is;
  }
  bool ended = true;
  gst_element_foreach_sink_pad(sink, NotEnded, &ended);
  return !ended;
}

void AddEnding(const GValue* item, gpointer data) {
  Ending& ending = *static_cast<Ending*>(data);
  auto* element = GST_ELEMENT(g_value_get_object(item));
  if (GST_IS_BIN(element)) return;
  if (IsSource(element)) {
    gst_element_foreach_src_pad(element, NotEnded, &ending.sources_ended);
  }
  const GParamSpec* stats =
      g_object_class_find_property(G_OBJECT_GET_CLASS(element), "stats");
  if (!GST_OBJECT_FLAG_IS_SET(element, GST_ELEMENT_FLAG_SINK) || !stats ||
      stats->value_type != GST_TYPE_STRUCTURE || !Finishes(element)) {
    return;
  }
  GstStructure* counted = nullptr;  // a GstBaseSink's
  g_object_get(element, "stats", &counted, nullptr);
  if (!counted) return;
  for (const char* what : {"rendered", "dropped"}) {
    guint64 buffers = 0;
    if (gst_structure_get_uint64(counted, what, &buffers)) {
      ending.arrived += buffers;
    }
  }
  gst_structure_free(counted);
}

// The pipeline's one EOS: whether it gets through now, and how many sources
// have yet to take it. A source takes it between two pushes and keeps its state
// locked until then: one that a sink holds up in a push waits for that sink to
// play.
struct PendingEos {
  std::mutex mutex;
  std::condition_variable taken;
  bool open = false;  // the pipeline plays, or is about to
  bool sent = false;
  int sources = 0;
};
constexpr std::chrono::milliseconds kEosTakenMs{
    3000};  // a pause waits so long for them at most
constexpr std::chrono::milliseconds kEosGivenOnMs{500};  // and a stop

}  // namespace

struct LivePipeline::Impl {
  struct PadInfo {
    SrcPadKey key;
    GstPad* pad = nullptr;
    std::string template_name;
    model::PadPresence presence = model::PadPresence::kSometimes;
    bool linked = false, unknown_data = false;
    bool spare = false;  // as in PadState
    int end = -1;        // index into ends
  };
  struct End {
    GstElement *bin = nullptr, *typefind = nullptr,
               *fakesink = nullptr;  // each holds a reference
  };
  enum class Link { kDone, kRefused, kFailed };

  model::Plan plan;
  FreePadMode free_pad_mode = FreePadMode::kFree;
  LogFn log;
  gint64 started = g_get_monotonic_time();
  GstElement* pipeline = nullptr;  // what the elements are built in: our own
                                   // pipeline, or a bin someone else owns
  bool owns_pipeline = true;
  GstBus* bus = nullptr;
  bool stopped = false;
  std::shared_ptr<PendingEos> pending_eos = std::make_shared<PendingEos>();
  std::set<std::string> silent;  // with its mutex: the sources that had given
                                 // nothing when the EOS was sent
  bool live = false;
  std::unique_ptr<Meter> meter;    // only with Options::meter
  std::unique_ptr<Frames> frames;  // the host ports

  mutable std::recursive_mutex mutex;
  std::vector<std::pair<std::string, GstElement*>>
      nodes;  // plan order; each holds a reference
  std::deque<PadInfo>
      pads;  // deque: a nested pad-added must not move a PadInfo in use
  std::vector<End> ends;
  std::set<GstPad*> handled;
  std::map<const model::Plan::Link*, GstPad*>
      reserved;  // Request sink pads whose link waits for its src pad; each
                 // holds a reference
  std::map<std::pair<std::string, std::string>, int>
      seen;  // (element, template) -> pads so far
  std::set<SrcPadKey> arrived;
  std::vector<SrcPadKey> missing, free_pads;
  std::vector<LinkRefusal> refused;
  std::optional<BuildError> failure;

  void Say(const std::string& line) const {
    if (!log) return;
    char stamp[32];
    std::snprintf(stamp, sizeof stamp, "%8.1f ms  ",
                  (g_get_monotonic_time() - started) / 1000.0);
    log(stamp + line);
  }

  void Fail(const std::string& element, const std::string& message) {
    std::lock_guard<std::recursive_mutex> lock(mutex);
    Say("problem " + element + ": " + message);
    if (!failure) {
      failure = BuildError{
          element,
          message};  // the first one is the cause, later ones follow from it
    }
  }

  GstElement* ByName(const std::string& name) const {
    for (const auto& n : nodes) {
      if (n.first == name) return n.second;
    }
    return nullptr;
  }

  std::optional<BuildError> WriteParam(const std::string& name,
                                       const std::string& text) const {
    if (const auto unknown = model::CheckValues(plan, {{name, text}})) {
      return BuildError{"", unknown->message};
    }
    const model::Plan::Param* p = plan.param(name);
    GstElement* element = ByName(p->element);
    if (!element) {
      return BuildError{p->element, "parameter '" + name +
                                        "': the pipeline has no element " +
                                        p->element};
    }
    if (auto bad = SetProperty(G_OBJECT(element), p->property, text,
                               p->element + "." + p->property)) {
      return BuildError{p->element, *bad};
    }
    Say("parameter: " + name + " -> " + p->element + "." + p->property + " = " +
        text);
    return std::nullopt;
  }

  // Everything that is not installed is told at once, not one thing per try.
  std::optional<BuildError> Absent() const {
    std::vector<std::string> factories;
    for (const auto& pe : plan.elements) factories.push_back(pe.factory);
    const std::vector<os::Absent> absent = NotInstalled(factories);
    if (absent.empty()) return std::nullopt;
    const auto first = std::ranges::find(plan.elements, absent.front().element,
                                         &model::Plan::Element::factory);
    return BuildError{first->name, os::Say(absent), absent};
  }

  std::optional<BuildError> Build(const Options& options) {
    if (auto error = Absent()) return error;
    frames = std::make_unique<Frames>(options.host_ports, plan);

    // 1. Every element first: a link target must exist before the first pad is
    // handled.
    for (const model::Plan::Element& pe : plan.elements) {
      GstElement* element =
          gst_element_factory_make(pe.factory.c_str(), pe.name.c_str());
      if (!element) {
        return BuildError{pe.name, pe.name + ": unable to create element '" +
                                       pe.factory + "'"};
      }
      Say("element: " + pe.name + " (" + pe.factory + ")");
      for (const auto& kv : pe.props) {
        if (auto bad = SetProperty(G_OBJECT(element), kv.first, kv.second,
                                   pe.name + "." + kv.first)) {
          gst_object_unref(element);
          return BuildError{pe.name, *bad};
        }
        Say("property: " + pe.name + "." + kv.first + " = " + kv.second);
      }
      if (!gst_bin_add(GST_BIN(pipeline), element)) {
        return BuildError{pe.name,
                          "unable to add " + pe.name + " to the pipeline"};
      }
      nodes.emplace_back(pe.name, GST_ELEMENT(gst_object_ref(element)));
    }

    // 2. Run-time parameters are written over the plan's own values.
    for (const auto& value : options.param_values) {
      if (auto error = WriteParam(value.first, value.second)) return error;
    }

    // 3. One handler serves every kind of src pad.
    if (options.meter) meter = std::make_unique<Meter>(pipeline);
    for (auto& node : nodes) {
      if (meter && !frames->Owns(node.first)) {
        meter->Watch(node.first, node.second);
      }
      g_signal_connect(node.second, "pad-added", G_CALLBACK(OnPadAdded), this);
      g_signal_connect(node.second, "no-more-pads", G_CALLBACK(OnNoMorePads),
                       this);
    }

    // 4. The pads that exist now: Always ones in the element's own order
    // (creation order, measured on 1.20), then the Request ones the plan asks
    // for.
    for (auto& node : nodes) {
      for (GstPad* pad : PadsOf(node.second, &GstElement::srcpads)) {
        OnSrcPad(node.second, pad);
        gst_object_unref(pad);
      }
    }
    for (const model::Plan::Element& pe : plan.elements) {
      for (const auto& request : pe.request_src) {
        for (int i = 0; i < request.second; ++i) {
          GstElement* element = ByName(pe.name);
          GstPad* pad = RequestPadOrNumbered(
              element, request.first, [this](const std::string& l) { Say(l); });
          if (!pad) {
            return BuildError{pe.name, pe.name + ": unable to request pad '" +
                                           request.first + "'"};
          }
          Say("request pad: " + pe.name + "." + GST_PAD_NAME(pad));
          OnSrcPad(element, pad);  // pad-added fired already; the handled set
                                   // drops the repeat
          gst_object_unref(pad);
        }
      }
    }
    ReserveSinks();
    if (free_pad_mode == FreePadMode::kGhostFree) GhostFreeSinks();
    frames->Attach([this](const std::string& name) { return ByName(name); });
    CheckNamed();
    std::lock_guard<std::recursive_mutex> lock(mutex);
    return failure;
  }

  // Sometimes pads come in another order each time, and a Request sink pad's
  // number can matter (nvstreammux: the stream's): the pads they will be linked
  // to are asked for now, in the links' order.
  void ReserveSinks() {
    std::lock_guard<std::recursive_mutex> lock(mutex);
    for (const model::Plan::Link& l : plan.links) {
      GstElement* sink = ByName(l.sink.element);
      if (arrived.count(l.src) ||
          !Comes(GST_PAD_SOMETIMES, ByName(l.src.element),
                 l.src.template_name) ||
          !Comes(GST_PAD_REQUEST, sink, l.sink.name)) {
        continue;
      }
      if (GstPad* pad = RequestPadOrNumbered(
              sink, l.sink.name, [this](const std::string& s) { Say(s); })) {
        reserved[&l] = pad;
      }
    }
  }

  static void OnPadAdded(GstElement* element, GstPad* pad, gpointer self) {
    Impl* impl = static_cast<Impl*>(self);
    if (impl->meter) {
      impl->meter->WatchPad(GST_OBJECT_NAME(element),
                            pad);  // before a link lets data through
    }
    impl->OnSrcPad(element, pad);
  }

  static void OnNoMorePads(GstElement* element, gpointer self) {
    Impl* impl = static_cast<Impl*>(self);
    impl->Say(std::string("no-more-pads: ") + GST_OBJECT_NAME(element));
    impl->CheckNumbered(GST_OBJECT_NAME(element));
  }

  // The one function every src pad goes through, Always, Sometimes and Request
  // alike.
  void OnSrcPad(GstElement* element, GstPad* pad) {
    if (GST_PAD_DIRECTION(pad) != GST_PAD_SRC) return;
    std::lock_guard<std::recursive_mutex> lock(mutex);
    if (stopped || !handled.insert(pad).second) return;

    const std::string element_name = GST_OBJECT_NAME(element);
    const std::string pad_name = GST_PAD_NAME(pad);
    const auto [template_name, presence] = pad_origin(pad);
    const bool always = presence == model::PadPresence::kAlways;
    int& ordinal = seen[{element_name, template_name}];
    PadInfo info;
    info.key =
        model::SrcKeyOf(element_name, pad_name, template_name, always, ordinal);
    info.pad = GST_PAD(gst_object_ref(pad));
    info.template_name = template_name;
    info.presence = presence;
    if (!always) ++ordinal;
    const model::Plan::Link* wanted = nullptr;
    for (const model::Plan::Link& l : plan.links) {
      if (l.src == info.key ||
          // How files from before 1.0 name the pad of autovideosrc, oggdemux
          // and others.
          l.src == SrcPadKey{element_name, pad_name, 0}) {
        wanted = &l;
        info.key = l.src;
      }
    }
    info.spare = !wanted && presence == model::PadPresence::kSometimes &&
                 LinksLateOutputOf(element_name);
    arrived.insert(info.key);
    pads.push_back(info);
    PadInfo& stored = pads.back();
    Say("src pad: " + element_name + "." + pad_name + " [" +
        model::PadText(info.key) + "]");

    if (wanted) {
      const Link result = link(stored, *wanted);
      if (result == Link::kDone) {
        stored.linked = true;
        gst_bin_sync_children_states(GST_BIN(
            pipeline));  // else a capsfilter made by the link stays in NULL
        return;
      }
      if (result == Link::kFailed) return;  // Fail() told why
      // refused: the pad stays free, so it is treated like any other free pad
    }
    if (stored.spare && free_pad_mode != FreePadMode::kGhostFree) {
      Say("not used: " + model::DisplayName(info.key));
      return;
    }
    if (free_pad_mode == FreePadMode::kTemporaryEnd) {
      AttachEnd(stored);
      return;
    }
    if (free_pad_mode == FreePadMode::kGhostFree) {
      Ghost(element_name, stored.pad);
      return;
    }
    free_pads.push_back(info.key);
    Say("free src pad: " + model::DisplayName(info.key));
  }

  bool LinksLateOutputOf(const std::string& element) const {
    return std::ranges::any_of(plan.links, [&](const model::Plan::Link& l) {
      return l.src.element == element && l.src.ordinal >= 0;
    });
  }

  // queue ! typefind ! fakesink in a bin of its own, behind a free src pad: it
  // reads the pad's caps.
  void AttachEnd(PadInfo& info) {
    const std::string name =
        "temp_" + info.key.element + "_" + GST_PAD_NAME(info.pad);
    GstElement* bin = gst_bin_new(name.c_str());
    GstElement* queue = gst_element_factory_make(kQueueFactory, nullptr);
    GstElement* typefind = gst_element_factory_make(kTypefindFactory, nullptr);
    GstElement* fakesink = gst_element_factory_make(kFakesinkFactory, nullptr);
    if (!queue || !typefind || !fakesink) {
      for (GstElement* e : {queue, typefind, fakesink}) {
        if (e) gst_object_unref(e);
      }
      gst_object_unref(bin);
      Fail(info.key.element,
           "unable to build a temporary end: queue, typefind or fakesink is "
           "missing");
      return;
    }
    gst_bin_add_many(GST_BIN(bin), queue, typefind, fakesink, nullptr);
    gst_element_link_many(queue, typefind, fakesink, nullptr);
    GstPad* inner = gst_element_get_static_pad(queue, kEndSinkPad);
    GstPad* ghost = gst_ghost_pad_new(kEndSinkPad, inner);
    gst_element_add_pad(bin, ghost);
    gst_object_unref(inner);
    ends.push_back({GST_ELEMENT(gst_object_ref(bin)),
                    GST_ELEMENT(gst_object_ref(typefind)),
                    GST_ELEMENT(gst_object_ref(fakesink))});
    info.end = static_cast<int>(ends.size()) - 1;
    gst_bin_add(GST_BIN(pipeline), bin);
    if (GST_PAD_LINK_FAILED(gst_pad_link(info.pad, ghost))) {
      Fail(info.key.element, "unable to link a temporary end to " +
                                 info.key.element + "." +
                                 GST_PAD_NAME(info.pad));
      return;
    }
    gst_element_sync_state_with_parent(bin);
    Say("temporary end: " + name);
  }

  void Ghost(const std::string& element, GstPad* pad) {
    const std::string name = model::OpenName(element, GST_PAD_NAME(pad));
    // The bin's class may have announced it (BinDefinition::pads).
    GstPadTemplate* announced = gst_element_class_get_pad_template(
        GST_ELEMENT_GET_CLASS(pipeline), name.c_str());
    GstPad* g = announced ? gst_ghost_pad_new_from_template(name.c_str(), pad,
                                                            announced)
                          : gst_ghost_pad_new(name.c_str(), pad);
    gst_pad_set_active(g, TRUE);
    if (!gst_element_add_pad(pipeline, g)) {
      Fail(element, "unable to add the ghost pad " + name);
      return;
    }
    Say("ghost pad: " + name);
  }

  // The Always sink pads no planned link goes to. One whose link waits for a
  // Sometimes pad is not free.
  void GhostFreeSinks() {
    for (const auto& node : nodes) {
      for (GstPad* pad : PadsOf(node.second, &GstElement::sinkpads)) {
        const SinkPadKey key{node.first, GST_PAD_NAME(pad)};
        const bool planned = std::any_of(
            plan.links.begin(), plan.links.end(),
            [&](const model::Plan::Link& l) { return l.sink == key; });
        if (!planned &&
            pad_origin(pad).presence == model::PadPresence::kAlways) {
          Ghost(node.first, pad);
        }
        gst_object_unref(pad);
      }
    }
  }

  // True when src is the typefind of a temporary end: that pad now carries
  // unknown data.
  bool MarkUnknownData(GstObject* src) {
    std::lock_guard<std::recursive_mutex> lock(mutex);
    for (PadInfo& p : pads) {
      if (p.end < 0 || GST_OBJECT(ends[p.end].typefind) != src) continue;
      p.unknown_data = true;
      Say("unknown data: " + model::DisplayName(p.key));
      return true;
    }
    return false;
  }

  static bool HasCaps(GstPad* pad) {
    GstCaps* caps = gst_pad_get_current_caps(pad);
    if (caps) gst_caps_unref(caps);
    return caps != nullptr;
  }

  bool EndsHaveCaps() const {
    for (const PadInfo& p : pads) {
      if (p.end < 0 || p.unknown_data) continue;
      GstPad* sink =
          gst_element_get_static_pad(ends[p.end].fakesink, kEndSinkPad);
      const bool has = HasCaps(sink);
      gst_object_unref(sink);
      if (!has) return false;
    }
    return true;
  }

  bool AllPlannedLinksConnected() const {
    for (const model::Plan::Link& l : plan.links) {
      if (std::none_of(pads.begin(), pads.end(), [&](const PadInfo& p) {
            return p.key == l.src && p.linked;
          })) {
        return false;
      }
    }
    for (const auto& node :
         nodes) {  // an element with Sometimes src pads has made at least one
      GstElementFactory* factory = gst_element_get_factory(node.second);
      if (!factory) continue;
      bool sometimes = false;
      for (const GList* t =
               gst_element_factory_get_static_pad_templates(factory);
           t && !sometimes; t = t->next) {
        const auto* tmpl = static_cast<const GstStaticPadTemplate*>(t->data);
        sometimes = tmpl->direction == GST_PAD_SRC &&
                    tmpl->presence == GST_PAD_SOMETIMES;
      }
      if (sometimes &&
          std::none_of(pads.begin(), pads.end(), [&](const PadInfo& p) {
            return p.key.element == node.first;
          })) {
        return false;
      }
    }
    return true;
  }

  bool AllLinkedPadsHaveCaps() const {
    if (pads.empty() || !AllPlannedLinksConnected() || !EndsHaveCaps()) {
      return false;
    }
    for (const PadInfo& p : pads) {
      if (!p.linked) continue;
      if (!HasCaps(p.pad)) return false;
      if (GstPad* peer = gst_pad_get_peer(p.pad)) {
        const bool has = HasCaps(peer);
        gst_object_unref(peer);
        if (!has) return false;
      }
    }
    return true;
  }

  int Negotiated() const {
    return static_cast<int>(std::count_if(
        pads.begin(), pads.end(),
        [](const PadInfo& p) { return p.linked && HasCaps(p.pad); }));
  }

  std::vector<PadState> PadStates() const {
    std::lock_guard<std::recursive_mutex> lock(mutex);
    std::vector<PadState> out;
    for (const auto& node : nodes) {
      for (const PadInfo& info : pads) {
        if (info.key.element != node.first) continue;
        PadState r;
        r.element = info.key.element;
        r.pad = GST_PAD_NAME(info.pad);
        r.identity = model::PadText(info.key);
        r.template_name = info.template_name;
        r.presence = info.presence;
        r.is_src = true;
        r.linked = info.linked;
        r.temporary_end = info.end >= 0;
        r.spare = info.spare;
        r.unknown_data = info.unknown_data;
        if (meter) r.passed = meter->Passed(info.pad);
        GstPad* read_from = info.end >= 0
                                ? gst_element_get_static_pad(
                                      ends[info.end].fakesink, kEndSinkPad)
                                : info.pad;
        GstCaps* caps = gst_pad_get_current_caps(
            read_from);  // a free pad has no caps of its own, its end has
        r.caps = CapsText(caps);
        if (caps) gst_caps_unref(caps);
        if (read_from != info.pad) gst_object_unref(read_from);
        GstCaps* allowed = gst_pad_get_allowed_caps(info.pad);
        r.allowed = CapsText(allowed);
        r.allowed_structures = Structures(allowed);
        if (allowed) gst_caps_unref(allowed);
        out.push_back(std::move(r));
      }
      for (GstPad* pad : PadsOf(node.second, &GstElement::sinkpads)) {
        PadState r;
        r.element = node.first;
        r.pad = GST_PAD_NAME(pad);
        const PadOrigin origin = pad_origin(pad);
        r.template_name = origin.template_name;
        r.presence = origin.presence;
        r.identity =
            model::SinkKeyOf(r.element, r.pad, r.template_name, r.presence)
                .name;
        r.linked = gst_pad_is_linked(pad);
        if (meter) r.passed = meter->Passed(pad);
        GstCaps* caps = gst_pad_get_current_caps(pad);
        r.caps = CapsText(caps);
        if (caps) gst_caps_unref(caps);
        out.push_back(std::move(r));
        gst_object_unref(pad);
      }
    }
    return out;
  }

  Link link(PadInfo& info, const model::Plan::Link& l) {
    const std::string label =
        model::DisplayName(info.key) + " -> " + model::DisplayName(l.sink);
    GstElement* sink_element = ByName(l.sink.element);
    if (!sink_element) {
      Fail(info.key.element, label + ": the target element does not exist");
      return Link::kFailed;
    }
    auto refuse = [&](const Why& why, bool at_sink = false) {
      refused.push_back({info.key, l.sink, why.reason, at_sink, why.between,
                         why.before_caps});
      Say("refused: " + label + ": " + why.reason);
      return Link::kRefused;
    };

    // A Request template asks for a new pad now; every other name must exist
    // already.
    const bool requested = Comes(GST_PAD_REQUEST, sink_element, l.sink.name);
    GstPad* sink_pad = nullptr;
    if (auto r = reserved.extract(&l)) {
      sink_pad = r.mapped();
    } else {
      sink_pad =
          requested
              ? RequestPadOrNumbered(sink_element, l.sink.name,
                                     [this](const std::string& s) { Say(s); })
              : gst_element_get_static_pad(sink_element, l.sink.name.c_str());
    }
    if (!sink_pad) {
      return refuse({requested ? "unable to request the sink pad"
                               : "the sink pad does not exist"},
                    true);
    }

    for (const auto& kv :
         l.sink_pad_props) {  // before linking: the pad's values
                              // can matter for negotiation
      if (auto bad =
              SetProperty(G_OBJECT(sink_pad), kv.first, kv.second,
                          model::DisplayName(l.sink) + "::" + kv.first)) {
        Fail(l.sink.element, *bad);
        if (requested) gst_element_release_request_pad(sink_element, sink_pad);
        gst_object_unref(sink_pad);
        return Link::kFailed;
      }
      Say("pad property: " + l.sink.element + "." + GST_PAD_NAME(sink_pad) +
          "::" + kv.first + " = " + kv.second);
    }

    GstCaps* filter =
        l.caps.empty() ? nullptr : gst_caps_from_string(l.caps.c_str());
    Link result = Link::kDone;
    if (!l.caps.empty() && !filter) {
      result = refuse({"the caps text cannot be read: " + Cut(l.caps)});
    } else if (!gst_element_link_pads_filtered(
                   ByName(info.key.element), GST_PAD_NAME(info.pad),
                   sink_element, GST_PAD_NAME(sink_pad), filter)) {
      result = refuse(WhyRefused(info.key.element, info.pad, sink_pad, filter,
                                 [this](GstPad* pad) { return OwnerOf(pad); }));
    }
    if (result == Link::kRefused && requested) {
      gst_element_release_request_pad(sink_element, sink_pad);
    }
    if (result == Link::kDone) {
      Say("link: " + label + (l.caps.empty() ? "" : " [" + Cut(l.caps) + "]"));
    }
    if (filter) gst_caps_unref(filter);
    gst_object_unref(sink_pad);
    return result;
  }

  void MarkMissing(const SrcPadKey& key, const char* how) {
    if (arrived.count(key) ||
        std::find(missing.begin(), missing.end(), key) != missing.end()) {
      return;
    }
    missing.push_back(key);
    Say(std::string(how) + model::DisplayName(key));
  }

  // Always pads exist from the start: a planned one that is not there is
  // missing at once.
  void CheckNamed() {
    std::lock_guard<std::recursive_mutex> lock(mutex);
    for (const model::Plan::Link& l : plan.links) {
      if (l.src.ordinal < 0) MarkMissing(l.src, "pad does not exist: ");
    }
  }

  // At no-more-pads only numbered pads can still be on their way.
  void CheckNumbered(const std::string& element) {
    std::lock_guard<std::recursive_mutex> lock(mutex);
    for (const model::Plan::Link& l : plan.links) {
      if (l.src.element == element && l.src.ordinal >= 0) {
        MarkMissing(l.src, "pad did not appear: ");
      }
    }
  }

  void CheckAll() {
    std::lock_guard<std::recursive_mutex> lock(mutex);
    for (const model::Plan::Link& l : plan.links) {
      MarkMissing(l.src, "pad did not appear: ");
    }
  }

  // An error that only the end made: of an element that was sent an EOS before
  // anything had come to it. What a source says is always its own.
  bool OnlyEnded(GstObject* src, const std::string& element) const {
    const std::lock_guard<std::mutex> lock(pending_eos->mutex);
    if (silent.empty() || !GST_IS_ELEMENT(src) ||
        GST_OBJECT_FLAG_IS_SET(src, GST_ELEMENT_FLAG_SOURCE)) {
      return false;
    }
    std::set<std::string> seen{element};
    for (std::vector<std::string> above{element}; !above.empty();) {
      const std::string name = above.back();
      above.pop_back();
      bool fed = false;
      for (const model::Plan::Link& l : plan.links) {
        if (l.sink.element != name) continue;
        fed = true;
        if (seen.insert(l.src.element).second) above.push_back(l.src.element);
      }
      if (!fed && !silent.contains(name)) return false;
    }
    return true;
  }

  // The plan element a bus message belongs to, even when a child deep inside it
  // spoke.
  std::string PlanElementOf(GstObject* src) const {
    std::string name = src ? GST_OBJECT_NAME(src) : "";
    GstObject* current = src ? GST_OBJECT(gst_object_ref(src)) : nullptr;
    while (current) {
      GstObject* parent = gst_object_get_parent(current);
      if (parent == GST_OBJECT(pipeline)) {
        name = GST_OBJECT_NAME(current);
        gst_object_unref(parent);
        gst_object_unref(current);
        break;
      }
      gst_object_unref(current);
      current = parent;
    }
    return name;
  }

  // The plan's element a pad belongs to; "" for the filter a link with caps has
  // in it.
  std::string OwnerOf(GstPad* pad) const {
    GstObject* parent = gst_object_get_parent(GST_OBJECT(pad));
    const std::string name = PlanElementOf(parent);
    if (parent) gst_object_unref(parent);
    return ByName(name) ? name : "";
  }

  // The src pad of the plan's element that feeds the filter this pad belongs
  // to; a reference of the caller's.
  static GstPad* BeforeFilter(GstPad* pad) {
    GstElement* filter = gst_pad_get_parent_element(pad);
    GstPad* in =
        filter ? gst_element_get_static_pad(filter, kEndSinkPad) : nullptr;
    GstPad* before = in ? gst_pad_get_peer(in) : nullptr;
    if (in) gst_object_unref(in);
    if (filter) gst_object_unref(filter);
    return before;
  }

  std::optional<Disagreement> Behind(GstMessage* error) const {
    if (!SaysNotNegotiated(error)) return std::nullopt;
    GstElement* from = ByName(PlanElementOf(GST_MESSAGE_SRC(error)));
    const auto bad = from ? FindBadLink(from) : std::nullopt;
    if (!bad) return std::nullopt;
    GstPad* src = GST_PAD(gst_object_ref(bad->src.get()));
    const bool behind_caps = OwnerOf(src).empty();
    if (behind_caps) {
      GstPad* before = BeforeFilter(src);
      gst_object_unref(src);
      src = before;
    }
    if (!src) return std::nullopt;
    model::Mismatch m = model::MismatchOf(bad->given, bad->asked);
    m.between = Installed(m.between);
    const std::string taker = OwnerOf(bad->sink.get());
    std::optional<Disagreement> out;
    std::lock_guard<std::recursive_mutex> lock(mutex);
    for (const PadInfo& info : pads) {
      if (info.pad != src) continue;
      out = Disagreement{
          info.key, model::Sentence(m, info.key.element, taker, behind_caps),
          m.between, taker.empty()};
    }
    gst_object_unref(src);
    return out;
  }

  // Whether a source has yet to take an EOS.
  bool OpenToEos(bool open) const {
    std::lock_guard<std::mutex> lock(pending_eos->mutex);
    pending_eos->open = open;
    return pending_eos->sources > 0;
  }

  void ForEach(GstIteratorForeachFunction what, gpointer data) const {
    GstIterator* all = gst_bin_iterate_recurse(GST_BIN(pipeline));
    gst_iterator_foreach(all, what, data);
    gst_iterator_free(all);
  }

  // Every source has given on the EOS it was sent. GStreamer aborts when a
  // source is closed between taking it and giving it on.
  void FinishEos() const {
    if (OpenToEos(false)) ForEach(EndSink, nullptr);  // one may hold it up
    PendingEos& eos = *pending_eos;
    const auto until = std::chrono::steady_clock::now() + kEosGivenOnMs;
    std::unique_lock<std::mutex> lock(eos.mutex);
    if (!eos.sent ||
        !eos.taken.wait_until(lock, until, [&] { return eos.sources == 0; })) {
      return;
    }
    lock.unlock();
    for (bool one_does = true;
         one_does && std::chrono::steady_clock::now() < until;) {
      one_does = false;
      ForEach(AddGivesOn, &one_does);
      if (one_does) {
        std::this_thread::sleep_for(std::chrono::microseconds(100));
      }
    }
  }

  void Stop() {
    {
      std::lock_guard<std::recursive_mutex> lock(mutex);
      if (stopped) return;
      stopped = true;
    }
    FinishEos();
    if (owns_pipeline) gst_element_set_state(pipeline, GST_STATE_NULL);
    std::lock_guard<std::recursive_mutex> lock(mutex);
    for (auto& node : nodes) {
      g_signal_handlers_disconnect_by_data(node.second, this);
    }
  }

  Impl() = default;
  Impl(const Impl&) = delete;
  Impl& operator=(const Impl&) = delete;
  ~Impl() {
    if (pipeline) Stop();
    meter.reset();  // after NULL: no streaming thread is inside a probe or a
                    // frame callback any more
    frames.reset();
    for (auto& node : nodes) gst_object_unref(node.second);
    for (PadInfo& p : pads) gst_object_unref(p.pad);
    for (auto& r : reserved) gst_object_unref(r.second);
    for (End& e : ends) {
      gst_object_unref(e.fakesink);
      gst_object_unref(e.typefind);
      gst_object_unref(e.bin);
    }
    if (bus) gst_object_unref(bus);
    if (pipeline && owns_pipeline) gst_object_unref(pipeline);
  }
};

LivePipeline::CreateResult LivePipeline::Create(const model::Plan& plan,
                                                const Options& options,
                                                LogFn log) {
  auto impl = std::make_unique<Impl>();
  impl->plan = plan;
  impl->free_pad_mode = options.free_pads;
  impl->log = std::move(log);
  impl->pipeline = gst_pipeline_new("gps-pipeline");
  impl->bus = gst_element_get_bus(impl->pipeline);
  if (options.with_pipeline) options.with_pipeline(impl->pipeline);
  if (auto error = impl->Build(options)) return {nullptr, error};
  return {std::unique_ptr<LivePipeline>(new LivePipeline(std::move(impl))),
          std::nullopt};
}

LivePipeline::LivePipeline(std::unique_ptr<Impl> impl)
    : impl_(std::move(impl)) {}

std::variant<std::unique_ptr<InBin>, BuildError> InBin::Build(
    _GstBin* bin, const model::Plan& plan, LogFn log) {
  auto impl = std::make_unique<LivePipeline::Impl>();
  impl->plan = plan;
  impl->free_pad_mode = FreePadMode::kGhostFree;
  impl->log = std::move(log);
  impl->pipeline = GST_ELEMENT(bin);
  impl->owns_pipeline = false;
  if (auto error = impl->Build(Options{})) return *error;
  return std::unique_ptr<InBin>(new InBin(std::move(impl)));
}

InBin::InBin(std::unique_ptr<LivePipeline::Impl> impl)
    : impl_(std::move(impl)) {}
InBin::~InBin() = default;

LivePipeline::~LivePipeline() = default;

bool LivePipeline::Play() {
  impl_->Say("PLAYING");
  impl_->OpenToEos(true);
  return gst_element_set_state(impl_->pipeline, GST_STATE_PLAYING) !=
         GST_STATE_CHANGE_FAILURE;
}

bool LivePipeline::Pause() {
  {
    // The sinks pause first: a source that had not taken its EOS by then never
    // would, and the pause would wait for it.
    PendingEos& eos = *impl_->pending_eos;
    std::unique_lock<std::mutex> lock(eos.mutex);
    if (!eos.taken.wait_for(lock, kEosTakenMs,
                            [&] { return eos.sources == 0; })) {
      impl_->Say("not pausing: a source has yet to take its EOS");
      return false;
    }
    eos.open = false;
  }
  impl_->Say("PAUSED");
  return gst_element_set_state(impl_->pipeline, GST_STATE_PAUSED) !=
         GST_STATE_CHANGE_FAILURE;
}

bool LivePipeline::Start() {
  const GstStateChangeReturn paused =
      gst_element_set_state(impl_->pipeline, GST_STATE_PAUSED);
  impl_->live = paused == GST_STATE_CHANGE_NO_PREROLL;
  if (paused == GST_STATE_CHANGE_FAILURE) {
    impl_->Say("PAUSED was refused, waiting for the bus message");
    return false;
  }
  impl_->Say(impl_->live ? "PLAYING (live)" : "PLAYING");
  impl_->OpenToEos(true);
  if (gst_element_set_state(impl_->pipeline, GST_STATE_PLAYING) ==
      GST_STATE_CHANGE_FAILURE) {
    impl_->Say("PLAYING was refused, waiting for the bus message");
    return false;
  }
  return true;
}

bool LivePipeline::IsLive() const { return impl_->live; }

std::optional<BusEvent> LivePipeline::PollBus(int timeout_ms) {
  const auto types = static_cast<GstMessageType>(
      GST_MESSAGE_ERROR | GST_MESSAGE_WARNING | GST_MESSAGE_EOS |
      GST_MESSAGE_ASYNC_DONE | GST_MESSAGE_LATENCY |
      (impl_->meter ? GST_MESSAGE_QOS : 0));
  GstMessage* msg = gst_bus_timed_pop_filtered(
      impl_->bus, static_cast<GstClockTime>(timeout_ms) * GST_MSECOND, types);
  if (!msg) return std::nullopt;
  if (GST_MESSAGE_TYPE(msg) ==
      GST_MESSAGE_QOS) {  // back at once: a stream of these must not hold the
                          // caller up
    impl_->meter->Qos(impl_->PlanElementOf(GST_MESSAGE_SRC(msg)), msg);
    gst_message_unref(msg);
    return std::nullopt;
  }
  if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_LATENCY) {
    // A source that came later, or an element that holds more: the sinks must
    // hear how long to wait, else they count every picture as late.
    gst_bin_recalculate_latency(GST_BIN(impl_->pipeline));
    gst_message_unref(msg);
    return std::nullopt;
  }
  BusEvent event{BusEvent::Kind::kEos, "", "", "", {}};
  if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_ASYNC_DONE) {
    const bool own =
        GST_MESSAGE_SRC(msg) ==
        GST_OBJECT(impl_->pipeline);  // a child's preroll says nothing yet
    gst_message_unref(msg);
    if (!own) return std::nullopt;
    impl_->Say("bus: ASYNC_DONE");
    event.kind = BusEvent::Kind::kAsyncDone;
    return event;
  }
  if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_EOS) {
    impl_->Say("bus: EOS");
  } else {
    GError* error = nullptr;
    gchar* debug = nullptr;
    event.element = impl_->PlanElementOf(GST_MESSAGE_SRC(msg));
    const bool is_error =
        GST_MESSAGE_TYPE(msg) == GST_MESSAGE_ERROR &&
        !impl_->OnlyEnded(GST_MESSAGE_SRC(msg), event.element);
    if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_ERROR) {
      gst_message_parse_error(msg, &error, &debug);
    } else {
      gst_message_parse_warning(msg, &error, &debug);
    }
    event.kind = is_error ? BusEvent::Kind::kError : BusEvent::Kind::kWarning;
    event.text = ErrorText(error, debug);
    event.message = event.element + ": " + event.text;
    impl_->Say(std::string("bus: ") + (is_error ? "ERROR " : "WARNING ") +
               event.message);
    if (is_error) event.disagreement = impl_->Behind(msg);
    if (event.disagreement) {
      impl_->Say("formats: " + event.disagreement->message);
    }
    if (is_error && impl_->MarkUnknownData(GST_MESSAGE_SRC(msg))) {
      event.kind = BusEvent::Kind::kUnknownData;
    }
    g_clear_error(&error);
    g_free(debug);
  }
  gst_message_unref(msg);
  return event;
}

bool LivePipeline::SendEos() {
  impl_->frames
      ->End();  // in any state: an end is only one more thing in their queue
  PendingEos& eos = *impl_->pending_eos;
  std::lock_guard<std::mutex> lock(eos.mutex);
  if (eos.sent) return true;  // a second one can make GStreamer abort
  if (!eos.open) {
    impl_->Say("not sending EOS: the pipeline is not playing");
    return false;
  }
  if (gst_element_get_state(impl_->pipeline, nullptr, nullptr, 0) ==
      GST_STATE_CHANGE_ASYNC) {
    // No picture has come out yet. A slow encoder may hold many: they are
    // finished too. With nothing under way there is nothing to finish.
    bool begun = false;
    impl_->ForEach(AddBegun, &begun);
    if (!begun) {
      impl_->Say("not sending EOS: the pipeline has not started");
      return false;
    }
  }
  impl_->Say("sending EOS");
  eos.sent = true;
  for (const auto& [name, element] : impl_->nodes) {
    if (GST_OBJECT_FLAG_IS_SET(element, GST_ELEMENT_FLAG_SOURCE) &&
        !HasBegun(element)) {
      impl_->silent.insert(name);
    }
  }
  impl_->ForEach(WatchRepeats, nullptr);
  // To each source itself, and on a thread of its own. An event sent to the
  // pipeline keeps the pipeline's state locked until every source has taken it,
  // and a source that waits for the pipeline to play never does.
  for (const auto& [name, element] : impl_->nodes) {
    if (!GST_OBJECT_FLAG_IS_SET(element, GST_ELEMENT_FLAG_SOURCE)) continue;
    ++eos.sources;
    gst_element_call_async(
        element,
        [](GstElement* source, gpointer data) {
          gst_element_send_event(source, gst_event_new_eos());
          PendingEos& eos = **static_cast<std::shared_ptr<PendingEos>*>(data);
          {
            std::lock_guard<std::mutex> done(eos.mutex);
            --eos.sources;
          }
          eos.taken.notify_all();
        },
        new std::shared_ptr<PendingEos>(impl_->pending_eos),
        [](gpointer data) {
          delete static_cast<std::shared_ptr<PendingEos>*>(data);
        });
  }
  return true;
}

Ending LivePipeline::ending() const {
  Ending ending;
  impl_->ForEach(AddEnding, &ending);
  for (const auto& [name, element] : impl_->nodes) {
    if (ending.writes.empty() &&
        GST_OBJECT_FLAG_IS_SET(element, GST_ELEMENT_FLAG_SINK) &&
        HasProperty(element, "location") && Unended(element)) {
      ending.writes = name;
    }
  }
  return ending;
}

std::string LivePipeline::Refusing() {
  std::string found;
  GstIterator* sinks_first = gst_bin_iterate_sorted(GST_BIN(impl_->pipeline));
  GValue item = G_VALUE_INIT;
  while (found.empty() &&
         gst_iterator_next(sinks_first, &item) == GST_ITERATOR_OK) {
    auto* element = GST_ELEMENT(g_value_get_object(&item));
    if (gst_element_set_state(element, GST_STATE_PAUSED) ==
        GST_STATE_CHANGE_FAILURE) {
      for (const auto& [name, node] : impl_->nodes) {
        if (node == element) found = name;
      }
    }
    g_value_reset(&item);
  }
  g_value_unset(&item);
  gst_iterator_free(sinks_first);
  return found;
}

void LivePipeline::CheckMissing() { impl_->CheckAll(); }

Snapshot LivePipeline::snapshot() const {
  std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
  return Snapshot{impl_->failure, impl_->missing, impl_->free_pads,
                  impl_->refused};
}

Readiness LivePipeline::readiness() const {
  std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
  return Readiness{impl_->EndsHaveCaps(), impl_->AllLinkedPadsHaveCaps(),
                   impl_->AllPlannedLinksConnected(), impl_->Negotiated()};
}

std::vector<PadState> LivePipeline::pads() const { return impl_->PadStates(); }

std::vector<model::MeterReading> LivePipeline::ReadMeter() {
  return impl_->meter ? impl_->meter->Read()
                      : std::vector<model::MeterReading>{};
}

std::optional<std::string> LivePipeline::SetParam(const std::string& name,
                                                  const std::string& text) {
  if (auto error = impl_->WriteParam(name, text)) return error->message;
  return std::nullopt;
}

std::optional<std::string> LivePipeline::param(const std::string& name) const {
  const model::Plan::Param* p = impl_->plan.param(name);
  GstElement* element = p ? impl_->ByName(p->element) : nullptr;
  return element ? PropertyText(G_OBJECT(element), p->property) : std::nullopt;
}

std::optional<std::string> LivePipeline::Push(const std::string& sink_port,
                                              const Frame& frame) {
  return impl_->frames->Push(sink_port, frame);
}

void LivePipeline::OnFrame(const std::string& src_port, FrameFn fn) {
  impl_->frames->OnFrame(src_port, std::move(fn));
}

void LivePipeline::Stop() { impl_->Stop(); }

}  // namespace gps::gst
