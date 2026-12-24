// meter.cc – see meter.h.
// SPDX-License-Identifier: MIT
#include "gst/pipeline/meter.h"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <gst/gst.h>

#include "model/meter/meter.h"

namespace gps::gst {

namespace {

// How many arrivals a queue's node remembers: more than a queue holds. Beyond
// that a waiting time is lost, no count.
constexpr std::size_t kMostArrivals = 10'000;

bool HasNumber(gpointer object, const char* name, GType type) {
  const GParamSpec* spec =
      g_object_class_find_property(G_OBJECT_GET_CLASS(object), name);
  return spec != nullptr && spec->value_type == type;
}
bool TellsHeld(gpointer object) {
  return HasNumber(object, "current-level-buffers", G_TYPE_UINT);
}
guint Held(gpointer object) {
  guint held = 0;
  g_object_get(object, "current-level-buffers", &held, nullptr);
  return held;
}

// How full a queue is: of its limits (buffers, bytes, time) the one it is
// closest to. A multiqueue has them once and a level at each input. -1: it has
// no limit, or is no queue.
double Fullness(GstElement* e) {
  double most = -1;
  const auto number = [](gpointer object, const std::string& name) {
    GValue value = G_VALUE_INIT;
    g_value_init(&value, G_TYPE_DOUBLE);
    g_object_get_property(G_OBJECT(object), name.c_str(), &value);
    const double got = g_value_get_double(&value);
    g_value_unset(&value);
    return got;
  };
  const auto look = [&](gpointer level_of) {
    for (const char* what : {"buffers", "bytes", "time"}) {
      const std::string level = std::string("current-level-") + what;
      const std::string limit = std::string("max-size-") + what;
      GObjectClass* here = G_OBJECT_GET_CLASS(level_of);
      if (!g_object_class_find_property(here, level.c_str()) ||
          !g_object_class_find_property(G_OBJECT_GET_CLASS(e), limit.c_str())) {
        continue;
      }
      const double may = number(e, limit);
      if (may <= 0) continue;  // no limit
      most = std::max(most, std::min(1.0, number(level_of, level) / may));
    }
  };
  if (TellsHeld(e)) {
    look(e);
    return most;
  }
  std::vector<GstPad*> pads;
  GST_OBJECT_LOCK(e);
  for (GList* l = e->sinkpads; l; l = l->next) {
    pads.push_back(GST_PAD(gst_object_ref(l->data)));
  }
  GST_OBJECT_UNLOCK(e);
  for (GstPad* pad : pads) {
    look(pad);
    gst_object_unref(pad);
  }
  return most;
}

// A number for the thread that asks, the same each time.
int ThisThread() {
  static std::atomic<int> last{0};
  thread_local int mine = 0;
  if (mine == 0) mine = ++last;
  return mine;
}

// queue2 may keep its data in a file or a ring: what comes out is then cut
// anew, and buffers cannot be compared.
bool CutsAnew(GstElement* e) {
  if (!HasNumber(e, "ring-buffer-max-size", G_TYPE_UINT64)) return false;
  guint64 ring = 0;
  gchar* file = nullptr;
  g_object_get(e, "ring-buffer-max-size", &ring, "temp-template", &file,
               nullptr);
  const bool cuts = ring > 0 || file != nullptr;
  g_free(file);
  return cuts;
}

}  // namespace

struct Meter::Impl {
  struct Node {
    std::string name;
    GstElement* element = nullptr;             // holds a reference
    std::atomic<std::uint64_t> in{0}, out{0};  // since the beginning
    std::uint64_t told_in = 0, told_out = 0;   // of those, by Read()
    std::atomic<std::uint64_t> cycles{0}, age_count{0};
    std::atomic<std::int64_t> processing_total_us{0}, age_total_us{0};
    std::atomic<std::int64_t> pending_since_us{
        0};  // the input that waits for an output; 0 = none
    std::atomic<bool> has_src_pad{false};
    std::atomic<int> in_thread{0}, out_thread{0};

    // A queue, by what it tells: an element with an input that says how many
    // buffers it holds, itself or (multiqueue) at each input.
    std::atomic<bool> is_queue{false};
    std::atomic<std::uint64_t> told_lost{0};
    std::atomic<std::uint64_t> flushed{0};  // emptied on purpose: not lost
    std::atomic<bool> flushing{false};      // until the next buffer comes
    std::mutex wait_mutex;
    std::unordered_map<const void*, std::int64_t>
        arrived;  // a buffer in the queue, and when it came
    std::uint64_t waited_count = 0;
    std::int64_t waited_total_us = 0;

    std::mutex qos_mutex;
    std::map<GstObject*, std::pair<std::uint64_t, std::uint64_t>>
        reporters;  // each one's counts so far
    std::uint64_t qos_processed = 0, qos_dropped = 0;
  };
  struct Probe {
    Impl* owner;
    Node* node;
    GstPad* pad;  // holds a reference
    bool is_src;
    gulong id = 0;
    std::atomic<std::uint64_t> last{0};  // buffers in what came last
    std::atomic<std::int64_t> passed{0};
    std::mutex segment_mutex;
    GstSegment segment;
  };

  GstElement* pipeline;
  bool live = false;      // Read()'s own; turns true once
  std::list<Node> nodes;  // a list: probes point into it
  std::mutex probes_mutex;
  std::list<Probe> probes;
  std::set<GstPad*> probed;

  Node* Find(const std::string& name) {
    auto at = std::find_if(nodes.begin(), nodes.end(),
                           [&](const Node& n) { return n.name == name; });
    return at == nodes.end() ? nullptr : &*at;
  }

  void Attach(Node& node, GstPad* pad) {
    std::lock_guard<std::mutex> lock(probes_mutex);
    if (!probed.insert(pad).second) return;
    Probe& p = probes.emplace_back();
    p.owner = this;
    p.node = &node;
    p.pad = GST_PAD(gst_object_ref(pad));
    p.is_src = GST_PAD_DIRECTION(pad) == GST_PAD_SRC;
    gst_segment_init(&p.segment, GST_FORMAT_UNDEFINED);
    if (p.is_src) node.has_src_pad = true;
    if (!p.is_src && (TellsHeld(node.element) || TellsHeld(pad))) {
      node.is_queue = true;
    }
    p.id = gst_pad_add_probe(
        pad,
        static_cast<GstPadProbeType>(GST_PAD_PROBE_TYPE_BUFFER |
                                     GST_PAD_PROBE_TYPE_BUFFER_LIST |
                                     GST_PAD_PROBE_TYPE_EVENT_DOWNSTREAM |
                                     GST_PAD_PROBE_TYPE_EVENT_FLUSH),
        OnData, &p, nullptr);
  }

  // Whether what comes out of the pad comes from a live source: the question
  // goes upstream to it, through every bin. A source that is not connected yet
  // (rtspsrc) says no at first.
  static bool IsLive(GstPad* src) {
    GstQuery* question = gst_query_new_latency();
    gboolean live = FALSE;
    if (gst_pad_query(src, question)) {
      gst_query_parse_latency(question, &live, nullptr, nullptr);
    }
    gst_query_unref(question);
    return live == TRUE;
  }
  // Asked of every src pad: a source the host program owns is not watched, and
  // a sink that does not wait for the clock says no for its source.
  bool AnyLive() {
    std::vector<GstPad*> pads;
    {
      std::lock_guard<std::mutex> lock(probes_mutex);
      for (const Probe& p : probes) {
        if (p.is_src) pads.push_back(p.pad);  // the probe keeps it
      }
    }
    return std::any_of(pads.begin(), pads.end(), IsLive);
  }

  // How late the buffer is: the pipeline's running time minus the buffer's; -1
  // when it cannot be told.
  std::int64_t AgeUs(Probe& p, GstBuffer* buffer) const {
    if (!GST_BUFFER_PTS_IS_VALID(buffer)) return -1;
    GstClockTime running = GST_CLOCK_TIME_NONE;
    {
      std::lock_guard<std::mutex> lock(p.segment_mutex);
      if (p.segment.format == GST_FORMAT_TIME) {
        running = gst_segment_to_running_time(&p.segment, GST_FORMAT_TIME,
                                              GST_BUFFER_PTS(buffer));
      }
    }
    if (!GST_CLOCK_TIME_IS_VALID(running)) return -1;
    GstClock* clock = gst_element_get_clock(pipeline);
    if (!clock) return -1;
    const GstClockTime now = gst_clock_get_time(clock),
                       base = gst_element_get_base_time(pipeline);
    gst_object_unref(clock);
    if (!GST_CLOCK_TIME_IS_VALID(base) || now < base) return -1;
    return now - base > running
               ? static_cast<std::int64_t>((now - base - running) / GST_USECOND)
               : 0;
  }

  static GstPadProbeReturn OnData(GstPad*, GstPadProbeInfo* info,
                                  gpointer data) {
    Probe& p = *static_cast<Probe*>(data);
    Node& node = *p.node;
    const GstPadProbeType type = GST_PAD_PROBE_INFO_TYPE(info);
    if (type & GST_PAD_PROBE_TYPE_EVENT_FLUSH) {
      if (!p.is_src) node.flushing = true;
      return GST_PAD_PROBE_OK;
    }
    if (type & GST_PAD_PROBE_TYPE_EVENT_DOWNSTREAM) {
      GstEvent* event = gst_pad_probe_info_get_event(info);
      if (GST_EVENT_TYPE(event) == GST_EVENT_SEGMENT) {
        std::lock_guard<std::mutex> lock(p.segment_mutex);
        gst_event_copy_segment(event, &p.segment);
      }
      return GST_PAD_PROBE_OK;
    }
    // One buffer, or several at once (an RTP payloader's packets).
    GstBuffer* first = nullptr;
    std::uint64_t count = 1;
    if (type & GST_PAD_PROBE_TYPE_BUFFER_LIST) {
      GstBufferList* list = gst_pad_probe_info_get_buffer_list(info);
      count = gst_buffer_list_length(list);
      if (count > 0) first = gst_buffer_list_get(list, 0);
    } else {
      first = gst_pad_probe_info_get_buffer(info);
    }
    if (first == nullptr) return GST_PAD_PROBE_OK;
    p.passed += static_cast<std::int64_t>(count);
    if (p.is_src) {
      p.owner->Out(p, first, count, GST_PAD_PROBE_INFO_DATA(info));
    } else {
      p.owner->In(p, count, GST_PAD_PROBE_INFO_DATA(info));
    }
    return GST_PAD_PROBE_OK;
  }

  static void In(Probe& p, std::uint64_t count, const void* what) {
    Node& node = *p.node;
    node.in_thread = ThisThread();
    const std::int64_t now = g_get_monotonic_time();
    if (!node.is_queue) {
      node.in += count;
      std::int64_t none = 0;
      node.pending_since_us.compare_exchange_strong(none, now);
      return;
    }
    if (node.flushing.exchange(false)) {
      const std::uint64_t known =
          node.out + HeldIn(node) + node.told_lost + node.flushed;
      if (node.in > known) node.flushed += node.in - known;
    }
    p.last = count;
    node.in += count;
    std::lock_guard<std::mutex> lock(node.wait_mutex);
    if (node.arrived.size() >= kMostArrivals) node.arrived.clear();
    node.arrived[what] = now;  // one thrown away may come again as another
  }

  void Out(Probe& p, GstBuffer* first, std::uint64_t count,
           const void* what) const {
    Node& node = *p.node;
    node.out_thread = ThisThread();
    node.out += count;
    if (const std::int64_t age = AgeUs(p, first); age >= 0) {
      node.age_total_us += age * static_cast<std::int64_t>(count);
      node.age_count += count;
    }
    const std::int64_t now = g_get_monotonic_time();
    if (node.is_queue) {
      std::lock_guard<std::mutex> lock(node.wait_mutex);
      const auto came = node.arrived.find(what);
      if (came == node.arrived.end()) return;
      node.waited_total_us += now - came->second;
      ++node.waited_count;
      node.arrived.erase(came);
    } else if (const std::int64_t since = node.pending_since_us.exchange(0)) {
      node.processing_total_us += std::max<std::int64_t>(0, now - since);
      ++node.cycles;
    }
  }

  static std::uint64_t HeldIn(const Node& n) {
    if (TellsHeld(n.element)) return Held(n.element);
    std::uint64_t held = 0;
    GST_OBJECT_LOCK(n.element);
    for (GList* l = n.element->sinkpads; l; l = l->next) held += Held(l->data);
    GST_OBJECT_UNLOCK(n.element);
    return held;
  }

  // What went into the queue, did not come out and is not in it. Its input
  // stands still meanwhile; what is just being put in counts as held.
  std::uint64_t Gone(const Node& n) {
    std::lock_guard<std::mutex> lock(probes_mutex);
    std::vector<GstPad*> still;
    std::uint64_t known = n.flushed;
    for (Probe& p : probes) {
      if (p.node != &n || p.is_src) continue;
      if (GST_PAD_STREAM_TRYLOCK(p.pad)) {
        still.push_back(p.pad);
      } else {
        known += p.last;
      }
    }
    known += HeldIn(n);  // before the output: it can only come to be less
    known += n.out;
    const std::uint64_t in = n.in;
    for (GstPad* pad : still) GST_PAD_STREAM_UNLOCK(pad);
    return in > known ? in - known : 0;
  }

  // What the queue threw away since the last answer.
  std::int64_t Lost(Node& n) {
    // The queue has taken a buffer out and not given it on yet: for that
    // moment it is nowhere. Two looks do not both meet it.
    const std::uint64_t gone = std::min(Gone(n), Gone(n));
    const std::uint64_t before = n.told_lost;
    if (n.flushing || gone <= before) return 0;
    n.told_lost = gone;
    return static_cast<std::int64_t>(gone - before);
  }
};

Meter::Meter(GstElement* pipeline) : impl_(std::make_unique<Impl>()) {
  impl_->pipeline = pipeline;
}

Meter::~Meter() {
  for (Impl::Probe& p : impl_->probes) {
    gst_pad_remove_probe(p.pad, p.id);
    gst_object_unref(p.pad);
  }
  for (Impl::Node& n : impl_->nodes) gst_object_unref(n.element);
}

void Meter::Watch(const std::string& name, GstElement* element) {
  Impl::Node& node = impl_->nodes.emplace_back();
  node.name = name;
  node.element = GST_ELEMENT(gst_object_ref(element));
  std::vector<GstPad*> pads;
  GST_OBJECT_LOCK(element);
  for (GList* l = element->pads; l; l = l->next) {
    pads.push_back(GST_PAD(gst_object_ref(l->data)));
  }
  GST_OBJECT_UNLOCK(element);
  for (GstPad* pad : pads) {
    impl_->Attach(node, pad);
    gst_object_unref(pad);
  }
}

void Meter::WatchPad(const std::string& name, GstPad* pad) {
  if (Impl::Node* node = impl_->Find(name)) impl_->Attach(*node, pad);
}

std::int64_t Meter::Passed(GstPad* pad) const {
  std::lock_guard<std::mutex> lock(impl_->probes_mutex);
  for (const Impl::Probe& p : impl_->probes) {
    if (p.pad == pad) return p.passed;
  }
  return 0;
}

void Meter::Qos(const std::string& name, GstMessage* message) {
  Impl::Node* node = impl_->Find(name);
  if (!node) return;
  GstFormat format = GST_FORMAT_UNDEFINED;
  guint64 processed = G_MAXUINT64, dropped = G_MAXUINT64;
  gst_message_parse_qos_stats(message, &format, &processed, &dropped);
  if (format != GST_FORMAT_BUFFERS || processed == G_MAXUINT64 ||
      dropped == G_MAXUINT64) {
    return;
  }
  // A message carries its sender's counts since the start; one lower than the
  // last began again.
  std::lock_guard<std::mutex> lock(node->qos_mutex);
  auto& last = node->reporters[GST_MESSAGE_SRC(message)];
  node->qos_processed +=
      processed >= last.first ? processed - last.first : processed;
  node->qos_dropped += dropped >= last.second ? dropped - last.second : dropped;
  last = {processed, dropped};
}

std::vector<model::MeterReading> Meter::Read() {
  std::vector<model::MeterReading> all;
  impl_->live = impl_->live || impl_->AnyLive();
  for (Impl::Node& n : impl_->nodes) {
    model::MeterReading& r = all.emplace_back();
    r.element = n.name;
    // Before the counts: what it says was lost has then come in.
    if (n.is_queue && !CutsAnew(n.element)) r.lost = impl_->Lost(n);
    r.in = n.in - n.told_in;
    r.out = n.out - n.told_out;
    n.told_in += r.in;
    n.told_out += r.out;
    r.cycles = n.cycles.exchange(0);
    r.processing_total_us = n.processing_total_us.exchange(0);
    const std::uint64_t ages = n.age_count.exchange(0);
    const std::int64_t age_total_us = n.age_total_us.exchange(0);
    if (impl_->live) {  // what a file gives has no age
      r.age_count = ages;
      r.age_total_us = age_total_us;
    }
    if (const std::int64_t since = n.pending_since_us; since && n.has_src_pad) {
      r.pending_ms =
          std::max<std::int64_t>(0, g_get_monotonic_time() - since) / 1000.0;
    }
    if (HasNumber(n.element, "current-level-time", G_TYPE_UINT64)) {
      guint64 held = 0;
      g_object_get(n.element, "current-level-time", &held, nullptr);
      r.queue_ms = static_cast<double>(held) / GST_MSECOND;
    }
    if (n.is_queue) r.queue_full = Fullness(n.element);
    r.in_thread = n.in_thread;
    r.out_thread = n.out_thread;
    {
      std::lock_guard<std::mutex> lock(n.wait_mutex);
      std::swap(r.waited_count, n.waited_count);
      std::swap(r.waited_total_us, n.waited_total_us);
    }
    std::lock_guard<std::mutex> lock(n.qos_mutex);
    std::swap(r.qos_processed, n.qos_processed);
    std::swap(r.qos_dropped, n.qos_dropped);
  }
  return all;
}

}  // namespace gps::gst
