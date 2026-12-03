// modulebin.cpp – see modulebin.h.
#include "modulebin.h"

namespace moduleexport {

QString moduleBinSource() {
    QString s;
    s += R"CPP(void copyStr(char* buf, size_t cap, const std::string& text) {
    if (!buf || cap == 0) return;
    const size_t n = std::min(text.size(), cap - 1);
    std::memcpy(buf, text.data(), n);
    buf[n] = '\0';
}

void scanBundledPlugins() {
    static std::once_flag once;
    std::call_once(once, [] {
        Dl_info dli{};
        if (!dladdr(reinterpret_cast<const void*>(&gps_pipeline_get_module_v1), &dli) || !dli.dli_fname) return;
        std::string path(dli.dli_fname);
        const size_t slash = path.find_last_of('/');
        if (slash == std::string::npos) return;
        const std::string pluginsDir = path.substr(0, slash) + "/plugins";
        struct stat st{};
        if (stat(pluginsDir.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) {
            if (GstRegistry* reg = gst_registry_get()) {
                gst_registry_scan_path(reg, pluginsDir.c_str());
            }
        }
    });
}

void ensureGstReady() {
    if (!gst_is_initialized()) {
        gst_init(nullptr, nullptr);
    }
    scanBundledPlugins();
}

GstPad* resolveSrcPad(GstElement* el, const char* padName) {
    if (!el || !padName) return nullptr;
    if (GstPad* p = gst_element_get_static_pad(el, padName)) return p;
    std::string name(padName);
    const size_t hash = name.find('#');
    if (hash != std::string::npos) {
        const std::string tmpl = name.substr(0, hash);
        const int idx = std::atoi(name.substr(hash + 1).c_str());
        int seen = 0;
        GstIterator* it = gst_element_iterate_src_pads(el);
        GValue item = G_VALUE_INIT;
        while (gst_iterator_next(it, &item) == GST_ITERATOR_OK) {
            GstPad* p = GST_PAD(g_value_get_object(&item));
            GstPadTemplate* pt = gst_pad_get_pad_template(p);
            if (pt && std::string(GST_PAD_TEMPLATE_NAME_TEMPLATE(pt)) == tmpl) {
                if (seen == idx) {
                    gst_object_ref(p);
                    g_value_unset(&item);
                    gst_iterator_free(it);
                    return p;
                }
                ++seen;
            }
            g_value_unset(&item);
        }
        gst_iterator_free(it);
    }
    return nullptr;
}

GstPad* resolveSinkPad(GstElement* el, const char* padName) {
    if (!el || !padName) return nullptr;
    if (GstPad* p = gst_element_get_static_pad(el, padName)) return p;
    if (std::strchr(padName, '%')) {
        return gst_element_request_pad_simple(el, padName);
    }
    return nullptr;
}

struct PendingDynamicLink {
    GstElement* srcElem = nullptr;
    std::string srcPad;
    GstElement* targetElem = nullptr;
    std::string targetPad;
    std::string caps;
    GstBin* bin = nullptr;
};

void onDynamicPadAdded(GstElement* src, GstPad* pad, gpointer data) {
    auto* pending = static_cast<PendingDynamicLink*>(data);
    if (!pending || !pending->bin || !pending->targetElem) return;
    const gchar* actualName = GST_PAD_NAME(pad);
    if (!actualName) return;
    // Match exact name or template prefix (before '#')
    std::string expected = pending->srcPad;
    const size_t hash = expected.find('#');
    if (hash != std::string::npos) expected = expected.substr(0, hash);
    if (std::string(actualName) != pending->srcPad &&
        std::string(actualName).rfind(expected.substr(0, expected.find('%')), 0) != 0) {
        return;
    }
    GstPad* sinkPad = resolveSinkPad(pending->targetElem, pending->targetPad.c_str());
    if (!sinkPad) return;
    if (gst_pad_is_linked(sinkPad)) {
        gst_object_unref(sinkPad);
        return;
    }
    if (!pending->caps.empty()) {
        GstElement* cf = gst_element_factory_make("capsfilter", nullptr);
        GstCaps* c = gst_caps_from_string(pending->caps.c_str());
        if (cf && c) {
            g_object_set(G_OBJECT(cf), "caps", c, nullptr);
            gst_caps_unref(c);
            gst_bin_add(pending->bin, cf);
            gst_element_sync_state_with_parent(cf);
            GstPad* cfSink = gst_element_get_static_pad(cf, "sink");
            GstPad* cfSrc = gst_element_get_static_pad(cf, "src");
            gst_pad_link(pad, cfSink);
            gst_pad_link(cfSrc, sinkPad);
            gst_object_unref(cfSink);
            gst_object_unref(cfSrc);
            gst_object_unref(sinkPad);
            return;
        }
        if (c) gst_caps_unref(c);
        if (cf) gst_object_unref(cf);
    }
    gst_pad_link(pad, sinkPad);
    gst_object_unref(sinkPad);
    (void)src;
}

bool buildGraphIntoBin(GstBin* bin, std::vector<PendingDynamicLink*>* dynamicLinks, std::string* errorOut) {
    std::map<std::string, GstElement*> byName;
    for (size_t i = 0; i < kElementCount; ++i) {
        const ElemDesc& desc = kElements[i];
        GstElement* el = gst_element_factory_make(desc.factory, desc.name);
        if (!el) {
            if (errorOut) *errorOut = std::string("Failed to create element '") + desc.name + "' (factory '" + desc.factory + "')";
            return false;
        }
        for (size_t p = 0; p < desc.prop_count; ++p) {
            gst_util_set_object_arg(G_OBJECT(el), desc.props[p].key, desc.props[p].value);
        }
        if (!gst_bin_add(bin, el)) {
            if (errorOut) *errorOut = std::string("Failed to add element '") + desc.name + "' to bin";
            gst_object_unref(el);
            return false;
        }
        for (size_t r = 0; r < desc.req_src_count; ++r) {
            for (int c = 0; c < desc.req_srcs[r].count; ++c) {
                if (GstPad* rp = gst_element_request_pad_simple(el, desc.req_srcs[r].tmpl)) {
                    gst_object_unref(rp);
                }
            }
        }
        byName[desc.name] = el;
    }

    for (size_t i = 0; i < kLinkCount; ++i) {
        const LinkDesc& l = kLinks[i];
        GstElement* srcEl = byName[l.src_elem];
        GstElement* sinkEl = byName[l.sink_elem];
        if (!srcEl || !sinkEl) {
            if (errorOut) *errorOut = std::string("Missing element for link ") + l.src_elem + " -> " + l.sink_elem;
            return false;
        }
        GstPad* srcPad = resolveSrcPad(srcEl, l.src_pad);
        if (!srcPad) {
            auto* pend = new PendingDynamicLink{srcEl, l.src_pad, sinkEl, l.sink_pad, l.caps ? l.caps : "", bin};
            if (dynamicLinks) dynamicLinks->push_back(pend);
            g_signal_connect(srcEl, "pad-added", G_CALLBACK(onDynamicPadAdded), pend);
            continue;
        }
        GstPad* sinkPad = resolveSinkPad(sinkEl, l.sink_pad);
        if (!sinkPad) {
            gst_object_unref(srcPad);
            if (errorOut) *errorOut = std::string("Failed to resolve sink pad ") + l.sink_elem + "." + l.sink_pad;
            return false;
        }
        bool linked = false;
        if (l.caps && l.caps[0] != '\0') {
            std::string cfName = std::string("gps_caps_") + std::to_string(i);
            GstElement* cf = gst_element_factory_make("capsfilter", cfName.c_str());
            GstCaps* caps = gst_caps_from_string(l.caps);
            if (cf && caps) {
                g_object_set(G_OBJECT(cf), "caps", caps, nullptr);
                gst_caps_unref(caps);
                gst_bin_add(bin, cf);
                GstPad* cfSink = gst_element_get_static_pad(cf, "sink");
                GstPad* cfSrc = gst_element_get_static_pad(cf, "src");
                linked = (gst_pad_link(srcPad, cfSink) == GST_PAD_LINK_OK) &&
                         (gst_pad_link(cfSrc, sinkPad) == GST_PAD_LINK_OK);
                gst_object_unref(cfSink);
                gst_object_unref(cfSrc);
            } else {
                if (caps) gst_caps_unref(caps);
                if (cf) gst_object_unref(cf);
            }
        } else {
            linked = (gst_pad_link(srcPad, sinkPad) == GST_PAD_LINK_OK);
        }
        gst_object_unref(srcPad);
        gst_object_unref(sinkPad);
        if (!linked) {
            if (errorOut) *errorOut = std::string("Failed to link ") + l.src_elem + "." + l.src_pad + " -> " + l.sink_elem + "." + l.sink_pad;
            return false;
        }
    }
    return true;
}

bool setExposedParam(GstBin* bin, const char* name, const char* value, std::string* errorOut) {
    const GpsRuntimeParamDesc* target = nullptr;
    for (size_t i = 0; i < kParamCount; ++i) {
        if (std::strcmp(kParams[i].name, name) == 0) {
            target = &kParams[i];
            break;
        }
    }
    if (!target) {
        if (errorOut) *errorOut = std::string("Unknown parameter: ") + (name ? name : "");
        return false;
    }
    GstElement* el = gst_bin_get_by_name(bin, target->element);
    if (!el) {
        if (errorOut) *errorOut = std::string("Element not found: ") + target->element;
        return false;
    }
    GParamSpec* spec = g_object_class_find_property(G_OBJECT_GET_CLASS(el), target->property);
    if (!spec) {
        gst_object_unref(el);
        if (errorOut) *errorOut = std::string("Property not found: ") + target->element + "." + target->property;
        return false;
    }
    gst_util_set_object_arg(G_OBJECT(el), target->property, value ? value : "");
    gst_object_unref(el);
    return true;
}

bool getExposedParam(GstBin* bin, const char* name, char* outBuf, size_t outCap) {
    if (!outBuf || outCap == 0) return false;
    const GpsRuntimeParamDesc* target = nullptr;
    for (size_t i = 0; i < kParamCount; ++i) {
        if (std::strcmp(kParams[i].name, name) == 0) {
            target = &kParams[i];
            break;
        }
    }
    if (!target) return false;
    GstElement* el = gst_bin_get_by_name(bin, target->element);
    if (!el) return false;
    GParamSpec* spec = g_object_class_find_property(G_OBJECT_GET_CLASS(el), target->property);
    if (!spec || !(spec->flags & G_PARAM_READABLE)) {
        gst_object_unref(el);
        return false;
    }
    GValue val = G_VALUE_INIT;
    g_value_init(&val, spec->value_type);
    g_object_get_property(G_OBJECT(el), target->property, &val);
    gchar* str = G_VALUE_HOLDS_STRING(&val) ? g_value_dup_string(&val) : gst_value_serialize(&val);
    copyStr(outBuf, outCap, str ? str : "");
    g_free(str);
    g_value_unset(&val);
    gst_object_unref(el);
    return true;
}

}  // namespace

)CPP";
    return s;
}

}  // namespace moduleexport
