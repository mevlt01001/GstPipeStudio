// moduleabi.cpp – see moduleabi.h.
#include "moduleabi.h"

#include "cescape.h"

namespace moduleexport {

QString moduleAbiSource(const QString& moduleName, const QString& version) {
    QString s;
    s += R"CPP(// ============================================================================
// Personality 1: runtime_sdk C99 ABI
// ============================================================================
struct GpsPipelineHandle {
    GstElement* pipeline = nullptr;
    std::vector<PendingDynamicLink*> dynamicLinks;
    std::map<std::string, GstElement*> appSrcs;
    struct SinkCallback {
        std::string portName;
        GpsRuntimeFrameCallback cb = nullptr;
        void* userData = nullptr;
        std::mutex* mutex = nullptr;
    };
    std::vector<SinkCallback*> sinkCallbacks;
    std::mutex cbMutex;
    GpsRuntimeLogCallback logCb = nullptr;
    void* logUserData = nullptr;
    std::chrono::steady_clock::time_point startTime;
    std::vector<GpsRuntimeElementMetric> metricsCache;
};

namespace {

void onFakesinkHandoff(GstElement* /*sink*/, GstBuffer* buf, GstPad* pad, gpointer userData) {
    auto* sc = static_cast<GpsPipelineHandle::SinkCallback*>(userData);
    if (!sc || !buf) return;
    GpsRuntimeFrameCallback cb = nullptr;
    void* ud = nullptr;
    {
        std::lock_guard<std::mutex> lock(*sc->mutex);
        cb = sc->cb;
        ud = sc->userData;
    }
    if (!cb) return;
    GstMapInfo map{};
    if (!gst_buffer_map(buf, &map, GST_MAP_READ)) return;
    gchar* capsStr = nullptr;
    if (pad) {
        if (GstCaps* caps = gst_pad_get_current_caps(pad)) {
            capsStr = gst_caps_to_string(caps);
            gst_caps_unref(caps);
        }
    }
    GpsRuntimeFrame frame{};
    frame.data = map.data;
    frame.size = map.size;
    frame.pts_ns = GST_BUFFER_PTS_IS_VALID(buf) ? GST_BUFFER_PTS(buf) : 0;
    frame.duration_ns = GST_BUFFER_DURATION_IS_VALID(buf) ? GST_BUFFER_DURATION(buf) : 0;
    frame.caps = capsStr ? capsStr : "";
    cb(sc->portName.c_str(), &frame, ud);
    g_free(capsStr);
    gst_buffer_unmap(buf, &map);
}

void emitLog(GpsPipelineHandle* h, int level, const std::string& msg) {
    GpsRuntimeLogCallback cb = nullptr;
    void* ud = nullptr;
    {
        std::lock_guard<std::mutex> lock(h->cbMutex);
        cb = h->logCb;
        ud = h->logUserData;
    }
    if (cb) cb(level, msg.c_str(), ud);
}

std::string drainBusError(GstElement* pipeline) {
    GstBus* bus = gst_element_get_bus(pipeline);
    if (!bus) return {};
    std::string out;
    while (GstMessage* msg = gst_bus_pop_filtered(bus, GST_MESSAGE_ERROR)) {
        GError* err = nullptr;
        gchar* dbg = nullptr;
        gst_message_parse_error(msg, &err, &dbg);
        if (err) {
            out = err->message ? err->message : "GStreamer error";
            g_error_free(err);
        }
        g_free(dbg);
        gst_message_unref(msg);
        if (!out.empty()) break;
    }
    gst_object_unref(bus);
    return out;
}

GpsPipelineHandle* abiCreate(char* errBuf, size_t errCap) {
    ensureGstReady();
    auto* h = new GpsPipelineHandle();
    h->pipeline = gst_pipeline_new()CPP";
    s += cEscape(moduleName);
    s += R"CPP();
    if (!h->pipeline) {
        copyStr(errBuf, errCap, "gst_pipeline_new failed");
        delete h;
        return nullptr;
    }
    std::string buildErr;
    if (!buildGraphIntoBin(GST_BIN(h->pipeline), &h->dynamicLinks, &buildErr)) {
        copyStr(errBuf, errCap, buildErr);
        gst_object_unref(h->pipeline);
        for (auto* p : h->dynamicLinks) delete p;
        delete h;
        return nullptr;
    }

    // Attach appsrc / fakesink adapters for any unlinked boundary ports
    for (size_t i = 0; i < kPortCount; ++i) {
        const PortMeta& pm = kPortMeta[i];
        GstElement* target = gst_bin_get_by_name(GST_BIN(h->pipeline), pm.elem);
        if (!target) continue;
        if (pm.direction == GPS_PORT_SINK) {
            std::string srcName = std::string("gps_appsrc_") + pm.name;
            GstElement* appsrc = gst_element_factory_make("appsrc", srcName.c_str());
            if (appsrc) {
                g_object_set(G_OBJECT(appsrc), "format", GST_FORMAT_TIME, "is-live", FALSE, nullptr);
                if (pm.caps && pm.caps[0] != '\0') {
                    if (GstCaps* c = gst_caps_from_string(pm.caps)) {
                        g_object_set(G_OBJECT(appsrc), "caps", c, nullptr);
                        gst_caps_unref(c);
                    }
                }
                gst_bin_add(GST_BIN(h->pipeline), appsrc);
                GstPad* srcPad = gst_element_get_static_pad(appsrc, "src");
                GstPad* sinkPad = resolveSinkPad(target, pm.pad);
                if (srcPad && sinkPad) gst_pad_link(srcPad, sinkPad);
                if (srcPad) gst_object_unref(srcPad);
                if (sinkPad) gst_object_unref(sinkPad);
                h->appSrcs[pm.name] = appsrc;
            }
        } else {
            std::string sinkName = std::string("gps_fakesink_") + pm.name;
            GstElement* fakesink = gst_element_factory_make("fakesink", sinkName.c_str());
            if (fakesink) {
                g_object_set(G_OBJECT(fakesink), "signal-handoffs", TRUE, "sync", FALSE, nullptr);
                gst_bin_add(GST_BIN(h->pipeline), fakesink);
                GstPad* srcPad = resolveSrcPad(target, pm.pad);
                GstPad* sinkPad = gst_element_get_static_pad(fakesink, "sink");
                if (srcPad && sinkPad) gst_pad_link(srcPad, sinkPad);
                if (srcPad) gst_object_unref(srcPad);
                if (sinkPad) gst_object_unref(sinkPad);
                auto* sc = new GpsPipelineHandle::SinkCallback{pm.name, nullptr, nullptr, &h->cbMutex};
                h->sinkCallbacks.push_back(sc);
                g_signal_connect(fakesink, "handoff", G_CALLBACK(onFakesinkHandoff), sc);
            }
        }
        gst_object_unref(target);
    }

    h->metricsCache.reserve(kElementCount);
    for (size_t i = 0; i < kElementCount; ++i) {
        GpsRuntimeElementMetric m{};
        m.element = kElements[i].name;
        m.age_ms = -1.0;
        m.queue_ms = -1.0;
        m.processing_ms = -1.0;
        m.drop_rate_percent = -1.0;
        h->metricsCache.push_back(m);
    }
    return h;
}

void abiDestroy(GpsPipelineHandle* h) {
    if (!h) return;
    if (h->pipeline) {
        gst_element_set_state(h->pipeline, GST_STATE_NULL);
        gst_object_unref(h->pipeline);
        h->pipeline = nullptr;
    }
    for (auto* p : h->dynamicLinks) delete p;
    for (auto* sc : h->sinkCallbacks) delete sc;
    delete h;
}

int abiStart(GpsPipelineHandle* h, char* errBuf, size_t errCap) {
    if (!h || !h->pipeline) return 0;
    h->startTime = std::chrono::steady_clock::now();
    const GstStateChangeReturn ret = gst_element_set_state(h->pipeline, GST_STATE_PLAYING);
    if (ret == GST_STATE_CHANGE_FAILURE) {
        std::string err = drainBusError(h->pipeline);
        if (err.empty()) err = "Failed to transition pipeline to PLAYING";
        copyStr(errBuf, errCap, err);
        emitLog(h, 3, err);
        return 0;
    }
    return 1;
}

int abiPause(GpsPipelineHandle* h, char* errBuf, size_t errCap) {
    if (!h || !h->pipeline) return 0;
    const GstStateChangeReturn ret = gst_element_set_state(h->pipeline, GST_STATE_PAUSED);
    if (ret == GST_STATE_CHANGE_FAILURE) {
        std::string err = drainBusError(h->pipeline);
        if (err.empty()) err = "Failed to transition pipeline to PAUSED";
        copyStr(errBuf, errCap, err);
        return 0;
    }
    return 1;
}

int abiStop(GpsPipelineHandle* h) {
    if (!h || !h->pipeline) return 0;
    gst_element_set_state(h->pipeline, GST_STATE_NULL);
    return 1;
}

int abiSendEos(GpsPipelineHandle* h) {
    if (!h || !h->pipeline) return 0;
    if (!h->appSrcs.empty()) {
        for (const auto& kv : h->appSrcs) {
            GstFlowReturn flow = GST_FLOW_OK;
            g_signal_emit_by_name(kv.second, "end-of-stream", &flow);
        }
        return 1;
    }
    return gst_element_send_event(h->pipeline, gst_event_new_eos()) ? 1 : 0;
}

int abiWaitForEos(GpsPipelineHandle* h, int64_t timeoutMs, char* errBuf, size_t errCap) {
    if (!h || !h->pipeline) return 0;
    GstBus* bus = gst_element_get_bus(h->pipeline);
    if (!bus) return 0;
    const GstClockTime timeout = timeoutMs < 0 ? GST_CLOCK_TIME_NONE : static_cast<GstClockTime>(timeoutMs) * GST_MSECOND;
    GstMessage* msg = gst_bus_timed_pop_filtered(bus, timeout, static_cast<GstMessageType>(GST_MESSAGE_EOS | GST_MESSAGE_ERROR));
    gst_object_unref(bus);
    if (!msg) {
        copyStr(errBuf, errCap, "Timed out waiting for EOS");
        return 0;
    }
    int ok = 1;
    if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_ERROR) {
        GError* err = nullptr;
        gchar* dbg = nullptr;
        gst_message_parse_error(msg, &err, &dbg);
        std::string text = (err && err->message) ? err->message : "Pipeline error";
        copyStr(errBuf, errCap, text);
        emitLog(h, 3, text);
        if (err) g_error_free(err);
        g_free(dbg);
        ok = 0;
    }
    gst_message_unref(msg);
    return ok;
}

int abiSetParam(GpsPipelineHandle* h, const char* name, const char* value, char* errBuf, size_t errCap) {
    if (!h || !h->pipeline) return 0;
    std::string err;
    if (!setExposedParam(GST_BIN(h->pipeline), name, value, &err)) {
        copyStr(errBuf, errCap, err);
        return 0;
    }
    return 1;
}

int abiGetParam(GpsPipelineHandle* h, const char* name, char* outBuf, size_t outCap) {
    if (!h || !h->pipeline) return 0;
    return getExposedParam(GST_BIN(h->pipeline), name, outBuf, outCap) ? 1 : 0;
}

int abiPushFrame(GpsPipelineHandle* h, const char* portName, const uint8_t* data, size_t size, uint64_t ptsNs,
                 const char* caps, char* errBuf, size_t errCap) {
    if (!h || !h->pipeline || !portName) return 0;
    auto it = h->appSrcs.find(portName);
    if (it == h->appSrcs.end()) {
        copyStr(errBuf, errCap, std::string("Unknown sink port: ") + portName);
        return 0;
    }
    if (caps && caps[0] != '\0') {
        if (GstCaps* c = gst_caps_from_string(caps)) {
            g_object_set(G_OBJECT(it->second), "caps", c, nullptr);
            gst_caps_unref(c);
        }
    }
    GstBuffer* buf = gst_buffer_new_allocate(nullptr, size, nullptr);
    if (!buf) {
        copyStr(errBuf, errCap, "Failed to allocate GstBuffer");
        return 0;
    }
    if (size > 0 && data) gst_buffer_fill(buf, 0, data, size);
    GST_BUFFER_PTS(buf) = ptsNs;
    GstFlowReturn flow = GST_FLOW_OK;
    g_signal_emit_by_name(it->second, "push-buffer", buf, &flow);
    gst_buffer_unref(buf);
    if (flow != GST_FLOW_OK) {
        copyStr(errBuf, errCap, "appsrc push-buffer failed");
        return 0;
    }
    return 1;
}

void abiSetFrameCallback(GpsPipelineHandle* h, const char* portName, GpsRuntimeFrameCallback cb, void* userData) {
    if (!h || !portName) return;
    std::lock_guard<std::mutex> lock(h->cbMutex);
    for (auto* sc : h->sinkCallbacks) {
        if (sc->portName == portName) {
            sc->cb = cb;
            sc->userData = userData;
        }
    }
}

void abiSetLogCallback(GpsPipelineHandle* h, GpsRuntimeLogCallback cb, void* userData) {
    if (!h) return;
    std::lock_guard<std::mutex> lock(h->cbMutex);
    h->logCb = cb;
    h->logUserData = userData;
}

int abiGetMetrics(GpsPipelineHandle* h, GpsRuntimeMetrics* outMetrics) {
    if (!h || !outMetrics) return 0;
    const auto now = std::chrono::steady_clock::now();
    outMetrics->elapsed_ms = std::chrono::duration<double, std::milli>(now - h->startTime).count();
    outMetrics->elements = h->metricsCache.empty() ? nullptr : h->metricsCache.data();
    outMetrics->element_count = h->metricsCache.size();
    return 1;
}

const GpsPipelineModuleV1 kModule = {
    GPS_PIPELINE_ABI_VERSION,
    )CPP";
    s += cEscape(moduleName) + ",\n    " + cEscape(version) + ",\n";
    s += R"CPP(    kParams,
    kParamCount,
    kPorts,
    kPortCount,
    abiCreate,
    abiDestroy,
    abiStart,
    abiPause,
    abiStop,
    abiSendEos,
    abiWaitForEos,
    abiSetParam,
    abiGetParam,
    abiPushFrame,
    abiSetFrameCallback,
    abiSetLogCallback,
    abiGetMetrics,
};

}  // namespace

extern "C" const GpsPipelineModuleV1* gps_pipeline_get_module_v1(void) {
    return &kModule;
}

)CPP";
    return s;
}

}  // namespace moduleexport
