// inspector.cpp – see inspector.h.
#include "inspector.h"
#include "gstcompat.h"
#include "nativeinfo.h"
#include "nativepad.h"

#include <algorithm>

namespace gps {
namespace {

bool ownedByBase(GParamSpec* spec) {
    return spec->owner_type == G_TYPE_OBJECT || spec->owner_type == GST_TYPE_OBJECT || spec->owner_type == GST_TYPE_PAD;
}

std::vector<PropertyInfo> classProperties(GObjectClass* klass) {
    guint n = 0;
    GParamSpec** specs = g_object_class_list_properties(klass, &n);
    std::vector<PropertyInfo> out;
    for (guint i = 0; i < n; ++i) {
        if (!ownedByBase(specs[i])) out.push_back(describeProperty(specs[i]));
    }
    g_free(specs);
    std::sort(out.begin(), out.end(), [](const PropertyInfo& a, const PropertyInfo& b) { return a.name < b.name; });
    return out;
}

bool startsWith(const std::string& text, const char* prefix) { return text.rfind(prefix, 0) == 0; }

FactoryEntry entryOf(GstElementFactory* factory) {
    FactoryEntry e;
    GstPluginFeature* feature = GST_PLUGIN_FEATURE(factory);
    e.factory = gst_plugin_feature_get_name(feature);
    e.plugin = orEmpty(gst_plugin_feature_get_plugin_name(feature));
    e.rank = static_cast<int>(gst_plugin_feature_get_rank(feature));
    e.klass = orEmpty(gst_element_factory_get_metadata(factory, GST_ELEMENT_METADATA_KLASS));
    e.longName = orEmpty(gst_element_factory_get_metadata(factory, GST_ELEMENT_METADATA_LONGNAME));
    bool hasSink = false, hasSrc = false;
    for (const GList* t = gst_element_factory_get_static_pad_templates(factory); t; t = t->next) {
        const GstStaticPadTemplate* tmpl = static_cast<const GstStaticPadTemplate*>(t->data);
        if (tmpl->direction == GST_PAD_SINK) {
            hasSink = true;
            if (tmpl->presence == GST_PAD_ALWAYS) e.hasAlwaysSink = true;
            else if (tmpl->presence == GST_PAD_SOMETIMES) e.hasSometimesSink = true;
            else if (tmpl->presence == GST_PAD_REQUEST) e.hasRequestSink = true;
        } else {
            hasSrc = true;
            if (tmpl->presence == GST_PAD_ALWAYS) e.hasAlwaysSrc = true;
            else if (tmpl->presence == GST_PAD_SOMETIMES) e.hasSometimesSrc = true;
            else if (tmpl->presence == GST_PAD_REQUEST) e.hasRequestSrc = true;
        }
    }
    e.isSource = !hasSink;
    e.isSink = hasSink && !hasSrc;
    e.nvidia = startsWith(e.plugin, "nv") || startsWith(e.factory, "nv") || startsWith(e.plugin, "deepstream") ||
               startsWith(e.factory, "deepstream");
    return e;
}

PadTemplateInfo templateOf(const GstStaticPadTemplate* stat, GstElementClass* klass) {
    PadTemplateInfo t;
    t.name = stat->name_template;
    t.direction = stat->direction == GST_PAD_SRC ? "src" : "sink";
    t.presence = presenceName(stat->presence);
    GstPadTemplate* tmpl = gst_element_class_get_pad_template(klass, stat->name_template);
    GstCaps* caps = tmpl ? gst_pad_template_get_caps(tmpl) : gst_static_caps_get(&const_cast<GstStaticPadTemplate*>(stat)->static_caps);
    t.caps = take(gst_caps_to_string(caps));
    t.structures = structuresOf(caps);
    gst_caps_unref(caps);
    if (tmpl) {
        GType padType = G_TYPE_NONE;
        g_object_get(tmpl, "gtype", &padType, NULL);
        if (padType != G_TYPE_NONE) {
            gpointer padClass = g_type_class_ref(padType);
            t.padProperties = classProperties(G_OBJECT_CLASS(padClass));
            g_type_class_unref(padClass);
        }
    }
    return t;
}

}  // namespace

std::vector<FactoryEntry> listFactories() {
    std::vector<FactoryEntry> out;
    GList* all = gst_registry_get_feature_list(gst_registry_get(), GST_TYPE_ELEMENT_FACTORY);
    for (GList* l = all; l; l = l->next) out.push_back(entryOf(GST_ELEMENT_FACTORY(l->data)));
    gst_plugin_feature_list_free(all);
    std::sort(out.begin(), out.end(), [](const FactoryEntry& a, const FactoryEntry& b) { return a.factory < b.factory; });
    return out;
}

bool inspectPluginFile(const std::string& path, std::vector<FactoryEntry>* out, std::string* error) {
    GError* why = nullptr;
    GstPlugin* plugin = gst_plugin_load_file(path.c_str(), &why);
    if (!plugin) {
        if (error) *error = why ? why->message : "Unable to load " + path;
        g_clear_error(&why);
        return false;
    }
    GList* features = gst_registry_get_feature_list_by_plugin(gst_registry_get(), gst_plugin_get_name(plugin));
    for (auto* item = features; item; item = item->next) {
        if (GST_IS_ELEMENT_FACTORY(item->data)) out->push_back(entryOf(GST_ELEMENT_FACTORY(item->data)));
    }
    gst_plugin_feature_list_free(features);
    gst_object_unref(plugin);
    if (!out->empty()) return true;
    if (error) *error = "The module did not register any element factories.";
    return false;
}

bool inspect(const std::string& name, ElementInfo* out, std::string* error) {
    GstElementFactory* found = gst_element_factory_find(name.c_str());
    if (!found) {
        if (error) *error = "element '" + name + "' was not found, its plugin may not be installed";
        return false;
    }
    GstPluginFeature* loaded = gst_plugin_feature_load(GST_PLUGIN_FEATURE(found));
    gst_object_unref(found);
    if (!loaded) {
        if (error) *error = "unable to load the plugin of element '" + name + "', its libraries may be missing";
        return false;
    }
    GstElementFactory* factory = GST_ELEMENT_FACTORY(loaded);
    gpointer klass = g_type_class_ref(gst_element_factory_get_element_type(factory));

    ElementInfo info;
    info.entry = entryOf(factory);
    info.description = orEmpty(gst_element_factory_get_metadata(factory, GST_ELEMENT_METADATA_DESCRIPTION));
    info.author = orEmpty(gst_element_factory_get_metadata(factory, GST_ELEMENT_METADATA_AUTHOR));
    for (const GList* t = gst_element_factory_get_static_pad_templates(factory); t; t = t->next) {
        info.padTemplates.push_back(templateOf(static_cast<const GstStaticPadTemplate*>(t->data), GST_ELEMENT_CLASS(klass)));
    }
    info.properties = classProperties(G_OBJECT_CLASS(klass));
    g_type_class_unref(klass);
    gst_object_unref(loaded);
    *out = info;
    return true;
}

bool compatibleFactories(const std::string& capsText, std::vector<std::string>* out, std::string* error) {
    GstCaps* caps = nullptr;
    if (!capsText.empty()) {
        caps = gst_caps_from_string(capsText.c_str());
        if (!caps) {
            if (error) *error = "the caps text cannot be read: '" + capsText + "'";
            return false;
        }
    }
    // Not gst_element_factory_list_get_elements(TYPE_ANY): it keeps only factories that have every type bit set.
    GList* all = gst_registry_get_feature_list(gst_registry_get(), GST_TYPE_ELEMENT_FACTORY);
    GList* fit = nullptr;
    if (caps) {
        fit = gst_element_factory_list_filter(all, caps, GST_PAD_SINK, FALSE);
        gst_caps_unref(caps);
    } else {
        for (GList* l = all; l; l = l->next) {
            GstElementFactory* f = GST_ELEMENT_FACTORY(l->data);
            if (gst_element_factory_get_num_pad_templates(f) == 0) continue;
            for (const GList* t = gst_element_factory_get_static_pad_templates(f); t; t = t->next) {
                if (static_cast<const GstStaticPadTemplate*>(t->data)->direction == GST_PAD_SINK) {
                    fit = g_list_prepend(fit, gst_object_ref(f));
                    break;
                }
            }
        }
    }
    gst_plugin_feature_list_free(all);
    fit = g_list_sort(fit, gst_plugin_feature_rank_compare_func);  // rank first, then name
    out->clear();
    for (GList* l = fit; l; l = l->next) out->push_back(gst_plugin_feature_get_name(GST_PLUGIN_FEATURE(l->data)));
    gst_plugin_feature_list_free(fit);
    return true;
}

bool parseCaps(const std::string& text, std::string* normalized, std::vector<StructureInfo>* out, std::string* error) {
    GstCaps* caps = text.empty() ? nullptr : gst_caps_from_string(text.c_str());
    if (!caps) {
        if (error) *error = "the caps text cannot be read: '" + text + "'";
        return false;
    }
    *normalized = take(gst_caps_to_string(caps));
    *out = structuresOf(caps);
    gst_caps_unref(caps);
    return true;
}

VersionInfo versionInfo(const std::vector<FactoryEntry>& entries) {
    guint major, minor, micro, nano;
    gst_version(&major, &minor, &micro, &nano);
    VersionInfo v;
    v.gstreamer.version = std::to_string(major) + "." + std::to_string(minor) + "." + std::to_string(micro);
    v.gstreamer.major = static_cast<int>(major);
    v.gstreamer.minor = static_cast<int>(minor);
    v.gstreamer.micro = static_cast<int>(micro);
    for (const FactoryEntry& e : entries) v.nvidia.elements += e.nvidia ? 1 : 0;
    v.nvidia.present = v.nvidia.elements > 0;
    GList* plugins = gst_registry_get_plugin_list(gst_registry_get());
    v.plugins.count = static_cast<int>(g_list_length(plugins));
    gst_plugin_list_free(plugins);
    v.plugins.elements = static_cast<int>(entries.size());
    return v;
}

std::vector<FactoryEntry> GstFactoryInspector::listFactories() const {
    return gps::listFactories();
}

bool GstFactoryInspector::inspectPluginFile(const std::string& path, std::vector<FactoryEntry>* out, std::string* error) const {
    return gps::inspectPluginFile(path, out, error);
}

bool GstFactoryInspector::inspect(const std::string& factory, ElementInfo* out, std::string* error) const {
    return gps::inspect(factory, out, error);
}

bool GstFactoryInspector::compatibleFactories(const std::string& capsText, std::vector<std::string>* out, std::string* error) const {
    return gps::compatibleFactories(capsText, out, error);
}

bool GstFactoryInspector::parseCaps(const std::string& text, std::string* normalized, std::vector<StructureInfo>* out,
                                      std::string* error) const {
    return gps::parseCaps(text, normalized, out, error);
}

}  // namespace gps
