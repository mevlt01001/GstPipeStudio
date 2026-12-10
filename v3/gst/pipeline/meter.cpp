// meter.cpp – see meter.h. Carried over from v2 gstreamer/telemetry/telemetry.cpp.
#include "gst/pipeline/meter.h"

#include <gst/base/gstbasesrc.h>
#include <gst/gst.h>

#include <algorithm>
#include <atomic>
#include <list>
#include <map>
#include <mutex>
#include <set>

namespace gps::gst {

struct Meter::Impl {
    struct Node {
        std::string name;
        GstElement* element = nullptr;  // holds a reference
        std::atomic<std::uint64_t> in{0}, out{0}, cycles{0}, ageCount{0};
        std::atomic<std::int64_t> processingTotalUs{0}, ageTotalUs{0};
        std::atomic<std::int64_t> pendingSinceUs{0};  // the input that waits for an output; 0 = none
        std::atomic<bool> hasSrcPad{false};
        std::mutex qosMutex;
        std::map<GstObject*, std::pair<std::uint64_t, std::uint64_t>> reporters;  // each one's counts so far
        std::uint64_t qosProcessed = 0, qosDropped = 0;
    };
    struct Probe {
        Impl* owner;
        Node* node;
        GstPad* pad;  // holds a reference
        bool isSrc;
        gulong id = 0;
        std::mutex segmentMutex;
        GstSegment segment;
    };

    GstElement* pipeline;
    std::atomic<bool> live{false};  // turns true once, perhaps while data already flows
    std::list<Node> nodes;          // a list: probes point into it
    std::mutex probesMutex;
    std::list<Probe> probes;
    std::set<GstPad*> probed;

    Node* find(const std::string& name) {
        auto at = std::find_if(nodes.begin(), nodes.end(), [&](const Node& n) { return n.name == name; });
        return at == nodes.end() ? nullptr : &*at;
    }

    void attach(Node& node, GstPad* pad) {
        std::lock_guard<std::mutex> lock(probesMutex);
        if (!probed.insert(pad).second) return;
        Probe& p = probes.emplace_back();
        p.owner = this;
        p.node = &node;
        p.pad = GST_PAD(gst_object_ref(pad));
        p.isSrc = GST_PAD_DIRECTION(pad) == GST_PAD_SRC;
        gst_segment_init(&p.segment, GST_FORMAT_UNDEFINED);
        if (p.isSrc) node.hasSrcPad = true;
        p.id = gst_pad_add_probe(pad, static_cast<GstPadProbeType>(GST_PAD_PROBE_TYPE_BUFFER | GST_PAD_PROBE_TYPE_EVENT_DOWNSTREAM), onData, &p, nullptr);
    }

    // How late the buffer is: the pipeline's running time minus the buffer's; -1 when it cannot be told.
    std::int64_t ageUs(Probe& p, GstBuffer* buffer) {
        if (!live || !GST_BUFFER_PTS_IS_VALID(buffer)) return -1;
        GstClockTime running = GST_CLOCK_TIME_NONE;
        {
            std::lock_guard<std::mutex> lock(p.segmentMutex);
            if (p.segment.format == GST_FORMAT_TIME) running = gst_segment_to_running_time(&p.segment, GST_FORMAT_TIME, GST_BUFFER_PTS(buffer));
        }
        if (!GST_CLOCK_TIME_IS_VALID(running)) return -1;
        GstClock* clock = gst_element_get_clock(pipeline);
        if (!clock) return -1;
        const GstClockTime now = gst_clock_get_time(clock), base = gst_element_get_base_time(pipeline);
        gst_object_unref(clock);
        if (!GST_CLOCK_TIME_IS_VALID(base) || now < base) return -1;
        return now - base > running ? static_cast<std::int64_t>((now - base - running) / GST_USECOND) : 0;
    }

    static GstPadProbeReturn onData(GstPad*, GstPadProbeInfo* info, gpointer data) {
        Probe& p = *static_cast<Probe*>(data);
        if (GST_PAD_PROBE_INFO_TYPE(info) & GST_PAD_PROBE_TYPE_EVENT_DOWNSTREAM) {
            GstEvent* event = gst_pad_probe_info_get_event(info);
            if (GST_EVENT_TYPE(event) == GST_EVENT_SEGMENT) {
                std::lock_guard<std::mutex> lock(p.segmentMutex);
                gst_event_copy_segment(event, &p.segment);
            }
            return GST_PAD_PROBE_OK;
        }
        GstBuffer* buffer = gst_pad_probe_info_get_buffer(info);
        if (!buffer) return GST_PAD_PROBE_OK;
        Node& node = *p.node;
        if (!p.isSrc) {
            ++node.in;
            std::int64_t none = 0;
            node.pendingSinceUs.compare_exchange_strong(none, g_get_monotonic_time());
            return GST_PAD_PROBE_OK;
        }
        ++node.out;
        if (const std::int64_t age = p.owner->ageUs(p, buffer); age >= 0) {
            node.ageTotalUs += age;
            ++node.ageCount;
        }
        if (const std::int64_t since = node.pendingSinceUs.exchange(0)) {
            node.processingTotalUs += std::max<std::int64_t>(0, g_get_monotonic_time() - since);
            ++node.cycles;
        }
        return GST_PAD_PROBE_OK;
    }
};

Meter::Meter(GstElement* pipeline) : impl_(std::make_unique<Impl>()) { impl_->pipeline = pipeline; }

Meter::~Meter() {
    for (Impl::Probe& p : impl_->probes) {
        gst_pad_remove_probe(p.pad, p.id);
        gst_object_unref(p.pad);
    }
    for (Impl::Node& n : impl_->nodes) gst_object_unref(n.element);
}

void Meter::watch(const std::string& name, GstElement* element) {
    Impl::Node& node = impl_->nodes.emplace_back();
    node.name = name;
    node.element = GST_ELEMENT(gst_object_ref(element));
    if (GST_IS_BASE_SRC(element) && gst_base_src_is_live(GST_BASE_SRC(element))) impl_->live = true;
    std::vector<GstPad*> pads;
    GST_OBJECT_LOCK(element);
    for (GList* l = element->pads; l; l = l->next) pads.push_back(GST_PAD(gst_object_ref(l->data)));
    GST_OBJECT_UNLOCK(element);
    for (GstPad* pad : pads) {
        impl_->attach(node, pad);
        gst_object_unref(pad);
    }
}

void Meter::watchPad(const std::string& name, GstPad* pad) {
    if (Impl::Node* node = impl_->find(name)) impl_->attach(*node, pad);
}

void Meter::live() { impl_->live = true; }

void Meter::qos(const std::string& name, GstMessage* message) {
    Impl::Node* node = impl_->find(name);
    if (!node) return;
    GstFormat format = GST_FORMAT_UNDEFINED;
    guint64 processed = G_MAXUINT64, dropped = G_MAXUINT64;
    gst_message_parse_qos_stats(message, &format, &processed, &dropped);
    if (format != GST_FORMAT_BUFFERS || processed == G_MAXUINT64 || dropped == G_MAXUINT64) return;
    // A message carries its sender's counts since the start; one lower than the last began again.
    std::lock_guard<std::mutex> lock(node->qosMutex);
    auto& last = node->reporters[GST_MESSAGE_SRC(message)];
    node->qosProcessed += processed >= last.first ? processed - last.first : processed;
    node->qosDropped += dropped >= last.second ? dropped - last.second : dropped;
    last = {processed, dropped};
}

std::vector<model::MeterReading> Meter::read() {
    std::vector<model::MeterReading> all;
    for (Impl::Node& n : impl_->nodes) {
        model::MeterReading& r = all.emplace_back();
        r.element = n.name;
        r.in = n.in.exchange(0);
        r.out = n.out.exchange(0);
        r.cycles = n.cycles.exchange(0);
        r.processingTotalUs = n.processingTotalUs.exchange(0);
        r.ageCount = n.ageCount.exchange(0);
        r.ageTotalUs = n.ageTotalUs.exchange(0);
        if (const std::int64_t since = n.pendingSinceUs; since && n.hasSrcPad)
            r.pendingMs = std::max<std::int64_t>(0, g_get_monotonic_time() - since) / 1000.0;
        GParamSpec* level = g_object_class_find_property(G_OBJECT_GET_CLASS(n.element), "current-level-time");
        if (level && level->value_type == G_TYPE_UINT64) {
            guint64 held = 0;
            g_object_get(n.element, level->name, &held, nullptr);
            r.queueMs = static_cast<double>(held) / GST_MSECOND;
        }
        std::lock_guard<std::mutex> lock(n.qosMutex);
        std::swap(r.qosProcessed, n.qosProcessed);
        std::swap(r.qosDropped, n.qosDropped);
    }
    return all;
}

}  // namespace gps::gst
