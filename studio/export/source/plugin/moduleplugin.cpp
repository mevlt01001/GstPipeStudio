// moduleplugin.cpp – see moduleplugin.h.
#include "moduleplugin.h"

#include "cescape.h"

namespace moduleexport {

QString modulePluginSource(const QString& moduleName, const QString& version, const QString& description) {
    QString s;
    s += R"CPP(// ============================================================================
// Personality 2: Native GStreamer Plugin (GstBin subclass)
// ============================================================================
namespace {

struct BinClass {
    GstBinClass parent;
};

struct BinInstance {
    GstBin parent;
    std::vector<PendingDynamicLink*>* dynamicLinks;
    std::string* buildError;
};

gpointer gParentClass = nullptr;

GParamSpec* targetParamSpec(const GpsRuntimeParamDesc& param) {
    const char* factoryName = nullptr;
    for (size_t i = 0; i < kElementCount; ++i) {
        if (std::strcmp(kElements[i].name, param.element) == 0) {
            factoryName = kElements[i].factory;
            break;
        }
    }
    if (!factoryName) return nullptr;
    GstElementFactory* factory = gst_element_factory_find(factoryName);
    if (!factory) return nullptr;
    GstPluginFeature* loaded = gst_plugin_feature_load(GST_PLUGIN_FEATURE(factory));
    gst_object_unref(factory);
    if (!loaded) return nullptr;
    gpointer klass = g_type_class_ref(gst_element_factory_get_element_type(GST_ELEMENT_FACTORY(loaded)));
    GParamSpec* spec = g_object_class_find_property(G_OBJECT_CLASS(klass), param.property);
    g_type_class_unref(klass);
    gst_object_unref(loaded);
    return spec;
}

GParamSpec* cloneParamSpec(const char* name, GParamSpec* t) {
    const gchar* nick = t ? g_param_spec_get_nick(t) : name;
    const gchar* blurb = (t && g_param_spec_get_blurb(t)) ? g_param_spec_get_blurb(t) : name;
    GParamFlags flags = static_cast<GParamFlags>(G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
    if (!t || !(t->flags & G_PARAM_WRITABLE)) return g_param_spec_string(name, nick, blurb, nullptr, flags);
    flags = static_cast<GParamFlags>(flags | (t->flags & (GST_PARAM_MUTABLE_READY | GST_PARAM_MUTABLE_PAUSED | GST_PARAM_MUTABLE_PLAYING)));
    switch (G_TYPE_FUNDAMENTAL(t->value_type)) {
    case G_TYPE_BOOLEAN: return g_param_spec_boolean(name, nick, blurb, G_PARAM_SPEC_BOOLEAN(t)->default_value, flags);
    case G_TYPE_INT: { auto* p = G_PARAM_SPEC_INT(t); return g_param_spec_int(name, nick, blurb, p->minimum, p->maximum, p->default_value, flags); }
    case G_TYPE_UINT: { auto* p = G_PARAM_SPEC_UINT(t); return g_param_spec_uint(name, nick, blurb, p->minimum, p->maximum, p->default_value, flags); }
    case G_TYPE_INT64: { auto* p = G_PARAM_SPEC_INT64(t); return g_param_spec_int64(name, nick, blurb, p->minimum, p->maximum, p->default_value, flags); }
    case G_TYPE_UINT64: { auto* p = G_PARAM_SPEC_UINT64(t); return g_param_spec_uint64(name, nick, blurb, p->minimum, p->maximum, p->default_value, flags); }
    case G_TYPE_FLOAT: { auto* p = G_PARAM_SPEC_FLOAT(t); return g_param_spec_float(name, nick, blurb, p->minimum, p->maximum, p->default_value, flags); }
    case G_TYPE_DOUBLE: { auto* p = G_PARAM_SPEC_DOUBLE(t); return g_param_spec_double(name, nick, blurb, p->minimum, p->maximum, p->default_value, flags); }
    case G_TYPE_STRING: return g_param_spec_string(name, nick, blurb, G_PARAM_SPEC_STRING(t)->default_value, flags);
    case G_TYPE_ENUM: return g_param_spec_enum(name, nick, blurb, t->value_type, G_PARAM_SPEC_ENUM(t)->default_value, flags);
    case G_TYPE_FLAGS: return g_param_spec_flags(name, nick, blurb, t->value_type, G_PARAM_SPEC_FLAGS(t)->default_value, flags);
    default: return g_param_spec_string(name, nick, blurb, nullptr, flags);
    }
}

void binSetProp(GObject* object, guint id, const GValue* value, GParamSpec*) {
    if (id == 0 || id > kParamCount) return;
    const GpsRuntimeParamDesc& param = kParams[id - 1];
    gchar* text = G_VALUE_HOLDS_STRING(value) ? g_value_dup_string(value) : gst_value_serialize(value);
    setExposedParam(GST_BIN(object), param.name, text ? text : "", nullptr);
    g_free(text);
}

void binGetProp(GObject* object, guint id, GValue* value, GParamSpec*) {
    if (id == 0 || id > kParamCount) return;
    const GpsRuntimeParamDesc& param = kParams[id - 1];
    GstElement* el = gst_bin_get_by_name(GST_BIN(object), param.element);
    if (!el) return;
    GParamSpec* spec = g_object_class_find_property(G_OBJECT_GET_CLASS(el), param.property);
    if (spec && (spec->flags & G_PARAM_READABLE)) {
        GValue cur = G_VALUE_INIT;
        g_value_init(&cur, spec->value_type);
        g_object_get_property(G_OBJECT(el), param.property, &cur);
        if (G_VALUE_TYPE(&cur) == G_VALUE_TYPE(value)) {
            g_value_copy(&cur, value);
        } else {
            gchar* str = gst_value_serialize(&cur);
            g_value_take_string(value, str);
        }
        g_value_unset(&cur);
    }
    gst_object_unref(el);
}

GstStateChangeReturn binChangeState(GstElement* element, GstStateChange transition) {
    auto* self = reinterpret_cast<BinInstance*>(element);
    if (transition == GST_STATE_CHANGE_NULL_TO_READY && self->buildError && !self->buildError->empty()) {
        GST_ELEMENT_ERROR(element, CORE, FAILED, ("%s", self->buildError->c_str()), (nullptr));
        return GST_STATE_CHANGE_FAILURE;
    }
    return GST_ELEMENT_CLASS(gParentClass)->change_state(element, transition);
}

void binFinalize(GObject* object) {
    auto* self = reinterpret_cast<BinInstance*>(object);
    if (self->dynamicLinks) {
        for (auto* p : *self->dynamicLinks) delete p;
        delete self->dynamicLinks;
        self->dynamicLinks = nullptr;
    }
    delete self->buildError;
    self->buildError = nullptr;
    G_OBJECT_CLASS(gParentClass)->finalize(object);
}

void binClassInit(gpointer gClass, gpointer) {
    gParentClass = g_type_class_peek_parent(gClass);
    GObjectClass* objClass = G_OBJECT_CLASS(gClass);
    objClass->set_property = binSetProp;
    objClass->get_property = binGetProp;
    objClass->finalize = binFinalize;
    GstElementClass* elemClass = GST_ELEMENT_CLASS(gClass);
    elemClass->change_state = binChangeState;
    gst_element_class_set_metadata(elemClass,
                                   )CPP";
    const QString desc = description.isEmpty() ? QString("Compiled GstPipeStudio pipeline: %1").arg(moduleName)
                                                    : description;
    s += cEscape(moduleName) + ", \"Generic/Bin\", " + cEscape(desc) + ", \"GstPipeStudio\");\n";
    s += R"CPP(
    for (size_t i = 0; i < kParamCount; ++i) {
        const GpsRuntimeParamDesc& param = kParams[i];
        if (!g_object_class_find_property(objClass, param.name)) {
            GParamSpec* target = targetParamSpec(param);
            g_object_class_install_property(objClass, static_cast<guint>(i + 1), cloneParamSpec(param.name, target));
        }
    }

    for (size_t i = 0; i < kPortCount; ++i) {
        const PortMeta& pm = kPortMeta[i];
        GstCaps* caps = (pm.caps && pm.caps[0] != '\0') ? gst_caps_from_string(pm.caps) : gst_caps_new_any();
        if (!caps) caps = gst_caps_new_any();
        GstPadTemplate* tmpl = gst_pad_template_new(pm.name, pm.direction == GPS_PORT_SINK ? GST_PAD_SINK : GST_PAD_SRC,
                                                    GST_PAD_ALWAYS, caps);
        gst_element_class_add_pad_template(elemClass, tmpl);
        gst_caps_unref(caps);
    }
}

void binInstanceInit(GTypeInstance* instance, gpointer) {
    auto* self = reinterpret_cast<BinInstance*>(instance);
    self->dynamicLinks = new std::vector<PendingDynamicLink*>();
    self->buildError = new std::string();
    scanBundledPlugins();
    if (!buildGraphIntoBin(GST_BIN(self), self->dynamicLinks, self->buildError)) {
        return;
    }
    for (size_t i = 0; i < kPortCount; ++i) {
        const PortMeta& pm = kPortMeta[i];
        GstElement* target = gst_bin_get_by_name(GST_BIN(self), pm.elem);
        if (!target) continue;
        GstPad* pad = (pm.direction == GPS_PORT_SINK) ? resolveSinkPad(target, pm.pad) : resolveSrcPad(target, pm.pad);
        if (pad) {
            GstPad* ghost = gst_ghost_pad_new(pm.name, pad);
            if (ghost) {
                gst_pad_set_active(ghost, TRUE);
                gst_element_add_pad(GST_ELEMENT(self), ghost);
            }
            gst_object_unref(pad);
        }
        gst_object_unref(target);
    }
}

gboolean pluginInit(GstPlugin* plugin) {
    scanBundledPlugins();
    GTypeInfo info{};
    info.class_size = sizeof(BinClass);
    info.class_init = binClassInit;
    info.instance_size = sizeof(BinInstance);
    info.instance_init = binInstanceInit;
    const GType gtype = g_type_register_static(GST_TYPE_BIN, )CPP";
    s += cEscape("GpsBin_" + moduleName);
    s += R"CPP(, &info, static_cast<GTypeFlags>(0));
    return gst_element_register(plugin, )CPP";
    s += cEscape(moduleName);
    s += R"CPP(, GST_RANK_NONE, gtype);
}

}  // namespace

#define PACKAGE "gstpipestudio"
GST_PLUGIN_DEFINE(GST_VERSION_MAJOR, GST_VERSION_MINOR, )CPP";
    s += moduleName + ", " + cEscape(desc) + ", pluginInit, " + cEscape(version) +
         ", \"MIT/X11\", \"gstpipestudio\", \"https://github.com/mevlt01001/GstPipeStudio\")\n";
    return s;
}

}  // namespace moduleexport
