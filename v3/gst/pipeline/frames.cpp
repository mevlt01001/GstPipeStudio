// frames.cpp – see frames.h. v2 studio/export's generated module (moduleabi.cpp).
#include "gst/pipeline/frames.h"

#include <mutex>

#include "gst/base/gst.h"

namespace gps::gst {
namespace {

// Core plumbing named like the temporary end's (docs/v3/module-guide.md §3).
const char* const kIn = "appsrc";
const char* const kOut = "fakesink";

// A host program may look the ends up by these names (v2 moduleabi.cpp).
std::string endName(const HostPort& port) { return std::string(port.isSrc ? "gps_fakesink_" : "gps_appsrc_") + port.name; }

struct Caps {
    explicit Caps(const std::string& text) : caps(gst_caps_from_string(text.c_str())) {}
    ~Caps() {
        if (caps) gst_caps_unref(caps);
    }
    Caps(const Caps&) = delete;
    Caps& operator=(const Caps&) = delete;
    bool exact() const { return caps && gst_caps_is_fixed(caps); }
    GstCaps* caps;
};

}  // namespace

struct Frames::Port {
    HostPort what;
    GstElement* end = nullptr;  // the pipeline's; it outlives this
    std::mutex mutex;           // of what follows
    std::string caps;           // sink port: what the appsrc was last told
    FrameFn fn;                 // src port

    bool setCaps(const std::string& text) {
        const Caps caps_(text);
        if (!caps_.exact()) return false;
        g_object_set(end, "caps", caps_.caps, nullptr);
        caps = text;
        return true;
    }

    static void onHandoff(GstElement*, GstBuffer* buffer, GstPad* pad, gpointer self) {
        Port* port = static_cast<Port*>(self);
        FrameFn fn;
        {
            std::lock_guard<std::mutex> lock(port->mutex);
            fn = port->fn;
        }
        GstMapInfo map;
        if (!fn || !gst_buffer_map(buffer, &map, GST_MAP_READ)) return;
        Frame frame;
        frame.data = map.data;
        frame.size = map.size;
        if (GST_BUFFER_PTS_IS_VALID(buffer)) frame.ptsNs = GST_BUFFER_PTS(buffer);
        if (GST_BUFFER_DURATION_IS_VALID(buffer)) frame.durationNs = GST_BUFFER_DURATION(buffer);
        if (GstCaps* caps = gst_pad_get_current_caps(pad)) {
            frame.caps = take(gst_caps_to_string(caps));
            gst_caps_unref(caps);
        }
        fn(frame);
        gst_buffer_unmap(buffer, &map);
    }
};

Frames::Frames(const std::vector<HostPort>& ports, model::Plan& plan) {
    for (const HostPort& p : ports) {
        const std::string end = endName(p);
        if (p.isSrc) {
            plan.elements.push_back({end, kOut, {{"signal-handoffs", "true"}, {"sync", "false"}}, {}});
            plan.links.push_back({{p.element, p.pad, -1}, {end, "sink"}, "", {}});
        } else {
            plan.elements.push_back({end, kIn, {{"format", "time"}, {"is-live", "false"}}, {}});
            plan.links.push_back({{end, "src", -1}, {p.element, p.pad}, "", {}});
        }
        auto port = std::make_unique<Port>();
        port->what = p;
        ports_[p.name] = std::move(port);
    }
}

Frames::~Frames() = default;

bool Frames::owns(const std::string& element) const {
    for (const auto& [name, port] : ports_) {
        if (endName(port->what) == element) return true;
    }
    return false;
}

void Frames::attach(const std::function<GstElement*(const std::string&)>& byName) {
    for (auto& [name, port] : ports_) {
        port->end = byName(endName(port->what));
        if (port->what.isSrc) g_signal_connect(port->end, "handoff", G_CALLBACK(Port::onHandoff), port.get());
        else port->setCaps(port->what.caps);  // a range or ANY is left out: GStreamer would choose a format of its own
    }
}

std::optional<std::string> Frames::push(const std::string& name, const Frame& frame) {
    const auto it = ports_.find(name);
    if (it == ports_.end() || it->second->what.isSrc) return "unknown sink port: " + name;
    if (frame.size > 0 && !frame.data) return "the frame has no data";
    Port& port = *it->second;
    std::lock_guard<std::mutex> lock(port.mutex);  // caps and the frame they belong to stay together
    if (!frame.caps.empty() && frame.caps != port.caps && !port.setCaps(frame.caps))
        return "the frame's caps are not one exact format: " + frame.caps;
    GstBuffer* buffer = gst_buffer_new_allocate(nullptr, frame.size, nullptr);
    if (!buffer) return "no memory for the frame";
    gst_buffer_fill(buffer, 0, frame.data, frame.size);
    GST_BUFFER_PTS(buffer) = frame.ptsNs;
    if (frame.durationNs) GST_BUFFER_DURATION(buffer) = frame.durationNs;
    GstFlowReturn flow = GST_FLOW_ERROR;
    g_signal_emit_by_name(port.end, "push-buffer", buffer, &flow);
    gst_buffer_unref(buffer);
    if (flow != GST_FLOW_OK) return std::string("appsrc push-buffer failed: ") + gst_flow_get_name(flow);
    return std::nullopt;
}

void Frames::onFrame(const std::string& name, FrameFn fn) {
    const auto it = ports_.find(name);
    if (it == ports_.end() || !it->second->what.isSrc) return;
    std::lock_guard<std::mutex> lock(it->second->mutex);
    it->second->fn = std::move(fn);
}

void Frames::end() {
    for (auto& [name, port] : ports_) {
        if (port->what.isSrc) continue;
        GstFlowReturn flow = GST_FLOW_OK;
        g_signal_emit_by_name(port->end, "end-of-stream", &flow);
    }
}

}  // namespace gps::gst
