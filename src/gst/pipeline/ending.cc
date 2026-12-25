// ending.cc – see ending.h.
// SPDX-License-Identifier: MIT
#include "gst/pipeline/ending.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "gst/base/gst.h"
#include "gst/pipeline/pipeline.h"

namespace gps::gst {

// The pipeline's one EOS: whether it gets through now, and how many sources
// have yet to take it. A source takes it between two pushes and keeps its state
// locked until then: one that a sink holds up in a push waits for that sink to
// play.
struct Ender::State {
  std::mutex mutex;
  std::condition_variable taken;
  bool open = false;  // the pipeline plays, or is about to
  bool refused = false;
  bool sent = false;
  int sources = 0;
  std::set<std::string> silent;         // when it was sent
  std::set<std::string> not_begun;      // when it was refused for that
  std::atomic<std::uint64_t> moved{0};  // buffers on their way to a file
  std::mutex mixers;  // one repeating element at a time looks at its mixer
};

namespace {

using State = Ender::State;

constexpr std::chrono::milliseconds kEosTakenMs{
    3000};  // a pause waits so long for the sources at most
constexpr std::chrono::milliseconds kEosGivenOnMs{500};  // and a stop
constexpr std::chrono::milliseconds kEosHeldUpMs{100};   // then it frees them

constexpr std::string_view kAppSrc = "GstAppSrc";
// Of a mixer's pad: its last picture stays until the other inputs end.
const char* const kStays = "repeat-after-eos";

bool AnyBin(GstElement* element) { return GST_IS_BIN(element) != 0; }

bool HasProperty(gpointer object, const char* name) {
  return g_object_class_find_property(G_OBJECT_GET_CLASS(object), name) !=
         nullptr;
}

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

// Whether another input of the pad's mixer ends for good. If each one's last
// picture stayed, the mixer would never end.
bool AnotherEnds(GstPad* mixed) {
  GstElement* mixer = gst_pad_get_parent_element(mixed);
  if (!mixer) return false;
  bool another = false;
  for (GstPad* pad : PadsOf(mixer, &GstElement::sinkpads)) {
    if (pad != mixed && gst_pad_is_linked(pad) && HasProperty(pad, kStays)) {
      gboolean stays = FALSE;
      g_object_get(pad, kStays, &stays, nullptr);
      another = another || stays == FALSE;
    }
    gst_object_unref(pad);
  }
  gst_object_unref(mixer);
  return another;
}

// A picture that is given again and again into a mixer (a logo, a background)
// stays in it until the film that it is mixed with has ended.
void StayInMixer(GstPad* from, State& state) {
  GstPad* at = PeerOf(from, AnyBin);
  while (at && !HasProperty(at, kStays)) {
    GstElement* element = gst_pad_get_parent_element(at);
    gst_object_unref(at);
    at = nullptr;
    if (!element) break;
    const std::vector<GstPad*> onward = PadsOf(element, &GstElement::srcpads);
    if (onward.size() == 1) at = PeerOf(onward.front(), AnyBin);
    for (GstPad* pad : onward) gst_object_unref(pad);
    gst_object_unref(element);
  }
  if (!at) return;
  const std::lock_guard<std::mutex> lock(state.mixers);
  if (AnotherEnds(at)) g_object_set(at, kStays, TRUE, nullptr);
  gst_object_unref(at);
}

// What a pad gives after the end was sent.
struct Given {
  std::shared_ptr<State> state;
  bool to_file = false;
  GstBuffer* last = nullptr;
};

// Counts what still moves towards a file. An element that gives one picture
// again and again (imagefreeze) would go on for ever: its input ended long ago.
// It hears that nobody wants more, and ends as if the element behind it had
// said so.
GstPadProbeReturn OnGiven(GstPad* pad, GstPadProbeInfo* info, gpointer data) {
  Given& given = *static_cast<Given*>(data);
  bool again = false;
  if ((GST_PAD_PROBE_INFO_TYPE(info) & GST_PAD_PROBE_TYPE_BUFFER) != 0) {
    GstBuffer* now = GST_PAD_PROBE_INFO_BUFFER(info);
    again =
        given.last && gst_buffer_n_memory(given.last) > 0 &&
        gst_buffer_n_memory(now) > 0 &&
        gst_buffer_peek_memory(given.last, 0) == gst_buffer_peek_memory(now, 0);
    gst_buffer_replace(&given.last, now);
  }
  if (!again && given.to_file) ++given.state->moved;
  if (!again || gst_pad_get_task_state(pad) != GST_TASK_STARTED) {
    return GST_PAD_PROBE_OK;
  }
  GstElement* element = gst_pad_get_parent_element(pad);
  const bool ended = element && InputsEnded(element);
  if (element) gst_object_unref(element);
  if (!ended) return GST_PAD_PROBE_OK;
  StayInMixer(pad, *given.state);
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

// Whether an element has given something. For one that is read, the reader
// tells it: a demuxer, behind a typefind that is read as well.
bool HasBegun(GstElement* element) {
  bool begun = false;
  gst_element_foreach_src_pad(element, HasGiven, &begun);
  for (GstPad* pad : PadsOf(element, &GstElement::srcpads)) {
    if (!begun && GST_PAD_MODE(pad) == GST_PAD_MODE_PULL) {
      if (GstPad* reads = PeerOf(pad, AnyBin)) {
        GstElement* reader = gst_pad_get_parent_element(reads);
        begun = reader && HasBegun(reader);
        if (reader) gst_object_unref(reader);
        gst_object_unref(reads);
      }
    }
    gst_object_unref(pad);
  }
  return begun;
}

// One that is not made from GstBaseSrc may not say that it is a source: nothing
// goes into it.
bool IsSource(GstElement* element) {
  if (GST_IS_BIN(element)) return false;
  if (GST_OBJECT_FLAG_IS_SET(element, GST_ELEMENT_FLAG_SOURCE)) return true;
  const GList* pads = gst_element_get_pad_template_list(element);
  for (const GList* it = pads; it; it = it->next) {
    if (GST_PAD_TEMPLATE_DIRECTION(it->data) == GST_PAD_SINK) return false;
  }
  return pads != nullptr;
}

// One element of the plan: it may be a bin that holds the source.
bool Gives(GstElement* element) {
  return IsSource(element) ||
         GST_OBJECT_FLAG_IS_SET(element, GST_ELEMENT_FLAG_SOURCE);
}

std::set<std::string> SilentOf(const Ender::Nodes& nodes) {
  std::set<std::string> silent;
  for (const auto& [name, element] : nodes) {
    if (Gives(element) && !HasBegun(element)) {
      silent.insert(name);
    }
  }
  return silent;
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
// It is asked to end. One that does not know how is ended for: its pad has
// given an EOS, so its next push comes back with that.
void AskToEnd(GstElement* source) {
  if (gst_element_send_event(source, gst_event_new_eos()) ||
      GST_OBJECT_FLAG_IS_SET(source, GST_ELEMENT_FLAG_SOURCE)) {
    return;
  }
  for (GstPad* pad : PadsOf(source, &GstElement::srcpads)) {
    if (Open(pad)) gst_pad_push_event(pad, gst_event_new_eos());
    gst_object_unref(pad);
  }
}

// A source that something behind it holds up in a push (a mixer that waits for
// another input) comes back from it. What it would still give is lost.
void FreeSource(const GValue* item, gpointer) {
  auto* element = GST_ELEMENT(g_value_get_object(item));
  if (!IsSource(element)) return;
  for (GstPad* pad : PadsOf(element, &GstElement::srcpads)) {
    if (Open(pad)) gst_pad_push_event(pad, gst_event_new_flush_start());
    gst_object_unref(pad);
  }
}

// An appsrc is left out: it takes an EOS as one more thing in its queue and has
// no such moment, and the pipeline may end before that queue is empty.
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

bool IsSink(GstElement* element) {
  return !GST_IS_BIN(element) &&
         GST_OBJECT_FLAG_IS_SET(element, GST_ELEMENT_FLAG_SINK);
}

void AddFinishing(const GValue* item, gpointer sinks) {
  auto* element = GST_ELEMENT(g_value_get_object(item));
  if (IsSink(element) && Finishes(element)) {
    static_cast<std::vector<GstElement*>*>(sinks)->push_back(element);
  }
}

// What stands before those sinks, at any depth. Only to compare with: it holds
// no reference.
std::set<GstElement*> Before(std::vector<GstElement*> sinks) {
  std::set<GstElement*> out;
  while (!sinks.empty()) {
    GstElement* element = sinks.back();
    sinks.pop_back();
    for (GstPad* pad : PadsOf(element, &GstElement::sinkpads)) {
      if (GstPad* gives = PeerOf(pad, AnyBin)) {
        if (GstElement* giver = gst_pad_get_parent_element(gives)) {
          if (out.insert(giver).second) sinks.push_back(giver);
          gst_object_unref(giver);  // the pipeline holds it
        }
        gst_object_unref(gives);
      }
      gst_object_unref(pad);
    }
  }
  return out;
}

struct Watch {
  std::shared_ptr<State> state;
  std::set<GstElement*> before_files;
};

// A queue may hold the same picture twice, and gives no more than it got.
void WatchGiven(const GValue* item, gpointer data) {
  const Watch& watch = *static_cast<Watch*>(data);
  auto* element = GST_ELEMENT(g_value_get_object(item));
  if (GST_IS_BIN(element) || HasProperty(element, "max-size-buffers")) return;
  if (IsSource(element)) return;
  for (GstPad* pad : PadsOf(element, &GstElement::srcpads)) {
    gst_pad_add_probe(
        pad,
        static_cast<GstPadProbeType>(GST_PAD_PROBE_TYPE_BUFFER |
                                     GST_PAD_PROBE_TYPE_BUFFER_LIST),
        OnGiven, new Given{watch.state, watch.before_files.contains(element)},
        [](gpointer given) {
          gst_buffer_replace(&static_cast<Given*>(given)->last, nullptr);
          delete static_cast<Given*>(given);
        });
    gst_object_unref(pad);
  }
}

// A sink that has yet to get its end.
void AddUnended(const GValue* item, gpointer one_is) {
  auto* element = GST_ELEMENT(g_value_get_object(item));
  if (!IsSink(element)) return;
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
  if (!IsSink(element) || !stats || stats->value_type != GST_TYPE_STRUCTURE ||
      !Finishes(element)) {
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

// Every element, at any depth.
void ForEach(GstElement* pipeline, GstIteratorForeachFunction what,
             gpointer data) {
  GstIterator* all = gst_bin_iterate_recurse(GST_BIN(pipeline));
  gst_iterator_foreach(all, what, data);
  gst_iterator_free(all);
}

}  // namespace

Ender::Ender(GstElement* const& pipeline, const Nodes& nodes)
    : pipeline_(pipeline), nodes_(nodes), state_(std::make_shared<State>()) {}

Ender::~Ender() = default;

void Ender::Open() {
  const std::lock_guard<std::mutex> lock(state_->mutex);
  state_->open = true;
}

void Ender::Refused() {
  const std::lock_guard<std::mutex> lock(state_->mutex);
  state_->refused = true;
}

bool Ender::Close() {
  std::unique_lock<std::mutex> lock(state_->mutex);
  if (!state_->taken.wait_for(lock, kEosTakenMs,
                              [&] { return state_->sources == 0; })) {
    return false;
  }
  state_->open = false;
  return true;
}

bool Ender::Send(const std::function<void(const std::string&)>& say) {
  const std::lock_guard<std::mutex> lock(state_->mutex);
  if (state_->sent) return true;  // a second one can make GStreamer abort
  // Before anything else is looked at: a source may begin meanwhile.
  state_->not_begun =
      state_->refused ? std::set<std::string>() : SilentOf(nodes_);
  if (!state_->open) {
    say("not sending EOS: the pipeline is not playing");
    return false;
  }
  if (gst_element_get_state(pipeline_, nullptr, nullptr, 0) ==
      GST_STATE_CHANGE_ASYNC) {
    // No picture has come out yet. A slow encoder may hold many: they are
    // finished too. With nothing under way there is nothing to finish.
    bool begun = false;
    ForEach(pipeline_, AddBegun, &begun);
    if (!begun) {
      say("not sending EOS: the pipeline has not started");
      return false;
    }
  }
  say("sending EOS");
  state_->sent = true;
  state_->silent = state_->not_begun;
  std::vector<GstElement*> files;
  ForEach(pipeline_, AddFinishing, &files);
  Watch watch{state_, Before(files)};
  ForEach(pipeline_, WatchGiven, &watch);
  // To each source itself, and on a thread of its own. An event sent to the
  // pipeline keeps the pipeline's state locked until every source has taken it,
  // and a source that waits for the pipeline to play never does.
  for (const auto& [name, element] : nodes_) {
    if (!Gives(element)) continue;
    ++state_->sources;
    gst_element_call_async(
        element,
        [](GstElement* source, gpointer data) {
          AskToEnd(source);
          State& state = **static_cast<std::shared_ptr<State>*>(data);
          {
            const std::lock_guard<std::mutex> done(state.mutex);
            --state.sources;
          }
          state.taken.notify_all();
        },
        new std::shared_ptr<State>(state_),
        [](gpointer data) {
          delete static_cast<std::shared_ptr<State>*>(data);
        });
  }
  return true;
}

std::set<std::string> Ender::Silent() const {
  const std::lock_guard<std::mutex> lock(state_->mutex);
  return state_->silent;
}

std::set<std::string> Ender::NotBegun() const {
  const std::lock_guard<std::mutex> lock(state_->mutex);
  return state_->not_begun;
}

// GStreamer aborts when a source is closed between taking an EOS and giving it
// on, and waits for ever for one that is held up in a push.
void Ender::Finish() {
  std::unique_lock<std::mutex> lock(state_->mutex);
  state_->open = false;
  const auto taken = [this] { return state_->sources == 0; };
  if (!taken()) {
    lock.unlock();
    ForEach(pipeline_, EndSink, nullptr);  // one may hold it up
    lock.lock();
  }
  if (!state_->sent) return;
  const auto until = std::chrono::steady_clock::now() + kEosGivenOnMs;
  if (!state_->taken.wait_for(lock, kEosHeldUpMs, taken)) {
    lock.unlock();
    ForEach(pipeline_, FreeSource, nullptr);
    lock.lock();
    if (!state_->taken.wait_until(lock, until, taken)) return;
  }
  lock.unlock();
  for (bool one_does = true;
       one_does && std::chrono::steady_clock::now() < until;) {
    one_does = false;
    ForEach(pipeline_, AddGivesOn, &one_does);
    if (one_does) std::this_thread::sleep_for(std::chrono::microseconds(100));
  }
}

Ending Ender::Progress() const {
  Ending ending;
  ForEach(pipeline_, AddEnding, &ending);
  ending.arrived += state_->moved;
  for (const auto& [name, element] : nodes_) {
    if (ending.writes.empty() &&
        GST_OBJECT_FLAG_IS_SET(element, GST_ELEMENT_FLAG_SINK) &&
        HasProperty(element, "location") && Unended(element)) {
      ending.writes = name;
    }
  }
  return ending;
}

}  // namespace gps::gst
