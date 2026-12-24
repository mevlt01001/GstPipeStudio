// meter.cc – see meter.h.
// SPDX-License-Identifier: MIT
#include "gst/pipeline/meter.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <gst/gst.h>

#include "model/meter/meter.h"

namespace gps::gst {

struct Meter::Impl {
  struct Node {
    std::string name;
    GstElement* element = nullptr;  // holds a reference
    std::atomic<std::uint64_t> in{0}, out{0}, cycles{0}, age_count{0};
    std::atomic<std::int64_t> processing_total_us{0}, age_total_us{0};
    std::atomic<std::int64_t> pending_since_us{
        0};  // the input that waits for an output; 0 = none
    std::atomic<bool> has_src_pad{false};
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
    p.id = gst_pad_add_probe(
        pad,
        static_cast<GstPadProbeType>(GST_PAD_PROBE_TYPE_BUFFER |
                                     GST_PAD_PROBE_TYPE_EVENT_DOWNSTREAM),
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
    if (GST_PAD_PROBE_INFO_TYPE(info) & GST_PAD_PROBE_TYPE_EVENT_DOWNSTREAM) {
      GstEvent* event = gst_pad_probe_info_get_event(info);
      if (GST_EVENT_TYPE(event) == GST_EVENT_SEGMENT) {
        std::lock_guard<std::mutex> lock(p.segment_mutex);
        gst_event_copy_segment(event, &p.segment);
      }
      return GST_PAD_PROBE_OK;
    }
    GstBuffer* buffer = gst_pad_probe_info_get_buffer(info);
    if (!buffer) return GST_PAD_PROBE_OK;
    Node& node = *p.node;
    if (!p.is_src) {
      ++node.in;
      std::int64_t none = 0;
      node.pending_since_us.compare_exchange_strong(none,
                                                    g_get_monotonic_time());
      return GST_PAD_PROBE_OK;
    }
    ++node.out;
    if (const std::int64_t age = p.owner->AgeUs(p, buffer); age >= 0) {
      node.age_total_us += age;
      ++node.age_count;
    }
    if (const std::int64_t since = node.pending_since_us.exchange(0)) {
      node.processing_total_us +=
          std::max<std::int64_t>(0, g_get_monotonic_time() - since);
      ++node.cycles;
    }
    return GST_PAD_PROBE_OK;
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
    r.in = n.in.exchange(0);
    r.out = n.out.exchange(0);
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
    GParamSpec* level = g_object_class_find_property(
        G_OBJECT_GET_CLASS(n.element), "current-level-time");
    if (level && level->value_type == G_TYPE_UINT64) {
      guint64 held = 0;
      g_object_get(n.element, level->name, &held, nullptr);
      r.queue_ms = static_cast<double>(held) / GST_MSECOND;
    }
    std::lock_guard<std::mutex> lock(n.qos_mutex);
    std::swap(r.qos_processed, n.qos_processed);
    std::swap(r.qos_dropped, n.qos_dropped);
  }
  return all;
}

}  // namespace gps::gst
