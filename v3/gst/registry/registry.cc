// registry.cc – see registry.h. Carried over from v2
// gstreamer/inspect/inspector.cpp.
// SPDX-License-Identifier: MIT
#include "gst/registry/registry.h"

#include <algorithm>

#include "gst/base/gst.h"
#include "gst/value/value.h"
#include "nvidia/badge/badge.h"

namespace gps::gst {
namespace {

std::string text(const char* t) { return t ? t : ""; }

// GObject's, GstObject's and GstPad's own properties (name, parent, direction,
// ...) are not the plan's business.
bool ownedByBase(GParamSpec* spec) {
  return spec->owner_type == G_TYPE_OBJECT ||
         spec->owner_type == GST_TYPE_OBJECT ||
         spec->owner_type == GST_TYPE_PAD;
}

std::vector<model::PropertyInfo> classProperties(GObjectClass* klass) {
  guint n = 0;
  GParamSpec** specs = g_object_class_list_properties(klass, &n);
  std::vector<model::PropertyInfo> out;
  for (guint i = 0; i < n; ++i) {
    if (!ownedByBase(specs[i])) out.push_back(describe(specs[i]));
  }
  g_free(specs);
  std::sort(out.begin(), out.end(),
            [](const auto& a, const auto& b) { return a.name < b.name; });
  return out;
}

model::FactoryEntry entryOf(GstElementFactory* factory) {
  model::FactoryEntry e;
  GstPluginFeature* feature = GST_PLUGIN_FEATURE(factory);
  e.factory = gst_plugin_feature_get_name(feature);
  e.plugin = text(gst_plugin_feature_get_plugin_name(feature));
  e.rank = static_cast<int>(gst_plugin_feature_get_rank(feature));
  e.klass = text(
      gst_element_factory_get_metadata(factory, GST_ELEMENT_METADATA_KLASS));
  e.longName = text(
      gst_element_factory_get_metadata(factory, GST_ELEMENT_METADATA_LONGNAME));
  bool hasSink = false, hasSrc = false;
  for (const GList* t = gst_element_factory_get_static_pad_templates(factory);
       t; t = t->next) {
    const auto* tmpl = static_cast<const GstStaticPadTemplate*>(t->data);
    const bool sink = tmpl->direction == GST_PAD_SINK;
    (sink ? hasSink : hasSrc) = true;
    switch (tmpl->presence) {
      case GST_PAD_ALWAYS:
        (sink ? e.hasAlwaysSink : e.hasAlwaysSrc) = true;
        break;
      case GST_PAD_SOMETIMES:
        (sink ? e.hasSometimesSink : e.hasSometimesSrc) = true;
        break;
      case GST_PAD_REQUEST:
        (sink ? e.hasRequestSink : e.hasRequestSrc) = true;
        break;
    }
  }
  e.isSource = !hasSink;  // the role, decided here only
  e.isSink = hasSink && !hasSrc;
  e.nvidia = nvidia::badge(e.plugin, e.factory);
  return e;
}

model::PadTemplateInfo templateOf(const GstStaticPadTemplate* stat,
                                  GstElementClass* klass) {
  model::PadTemplateInfo t;
  t.name = stat->name_template;
  t.isSrc = stat->direction == GST_PAD_SRC;
  t.presence = presenceOf(stat->presence);
  GstPadTemplate* tmpl =
      gst_element_class_get_pad_template(klass, stat->name_template);
  GstCaps* caps =
      tmpl ? gst_pad_template_get_caps(tmpl)
           : gst_static_caps_get(
                 &const_cast<GstStaticPadTemplate*>(stat)->static_caps);
  t.caps = take(gst_caps_to_string(caps));
  t.structures = structures(caps);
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

std::vector<model::FactoryEntry> factories() {
  std::vector<model::FactoryEntry> out;
  GList* all = gst_registry_get_feature_list(gst_registry_get(),
                                             GST_TYPE_ELEMENT_FACTORY);
  for (GList* l = all; l; l = l->next)
    out.push_back(entryOf(GST_ELEMENT_FACTORY(l->data)));
  gst_plugin_feature_list_free(all);
  std::sort(out.begin(), out.end(),
            [](const auto& a, const auto& b) { return a.factory < b.factory; });
  return out;
}

std::variant<model::FactoryInfo, std::string> factory(const std::string& name) {
  GstElementFactory* found = gst_element_factory_find(name.c_str());
  if (!found)
    return "element '" + name +
           "' was not found, its plugin may not be installed";
  GstPluginFeature* loaded = gst_plugin_feature_load(GST_PLUGIN_FEATURE(found));
  gst_object_unref(found);
  if (!loaded)
    return "unable to load the plugin of element '" + name +
           "', its libraries may be missing";
  GstElementFactory* f = GST_ELEMENT_FACTORY(loaded);
  gpointer klass = g_type_class_ref(gst_element_factory_get_element_type(f));
  model::FactoryInfo info;
  info.entry = entryOf(f);
  info.description = text(
      gst_element_factory_get_metadata(f, GST_ELEMENT_METADATA_DESCRIPTION));
  info.author =
      text(gst_element_factory_get_metadata(f, GST_ELEMENT_METADATA_AUTHOR));
  for (const GList* t = gst_element_factory_get_static_pad_templates(f); t;
       t = t->next)
    info.padTemplates.push_back(
        templateOf(static_cast<const GstStaticPadTemplate*>(t->data),
                   GST_ELEMENT_CLASS(klass)));
  info.properties = classProperties(G_OBJECT_CLASS(klass));
  g_type_class_unref(klass);
  gst_object_unref(loaded);
  return info;
}

std::variant<std::vector<std::string>, std::string> compatible(
    const std::string& capsText) {
  GstCaps* caps = nullptr;
  if (!capsText.empty()) {
    caps = gst_caps_from_string(capsText.c_str());
    if (!caps) return "the caps text cannot be read: '" + capsText + "'";
  }
  // Not gst_element_factory_list_get_elements(TYPE_ANY): it keeps only
  // factories that have every type bit set.
  GList* all = gst_registry_get_feature_list(gst_registry_get(),
                                             GST_TYPE_ELEMENT_FACTORY);
  GList* fit = nullptr;
  if (caps) {
    fit = gst_element_factory_list_filter(all, caps, GST_PAD_SINK, FALSE);
    gst_caps_unref(caps);
  } else {
    for (GList* l = all; l; l = l->next) {
      GstElementFactory* f = GST_ELEMENT_FACTORY(l->data);
      for (const GList* t = gst_element_factory_get_static_pad_templates(f); t;
           t = t->next) {
        if (static_cast<const GstStaticPadTemplate*>(t->data)->direction ==
            GST_PAD_SINK) {
          fit = g_list_prepend(fit, gst_object_ref(f));
          break;
        }
      }
    }
  }
  gst_plugin_feature_list_free(all);
  fit = g_list_sort(
      fit, gst_plugin_feature_rank_compare_func);  // rank first, then name
  std::vector<std::string> out;
  for (GList* l = fit; l; l = l->next)
    out.push_back(gst_plugin_feature_get_name(GST_PLUGIN_FEATURE(l->data)));
  gst_plugin_feature_list_free(fit);
  return out;
}

std::variant<std::vector<model::FactoryEntry>, std::string> pluginFile(
    const std::string& path) {
  GError* why = nullptr;
  GstPlugin* plugin = gst_plugin_load_file(path.c_str(), &why);
  if (!plugin) {
    const std::string message = why ? why->message : "Unable to load " + path;
    g_clear_error(&why);
    return message;
  }
  std::vector<model::FactoryEntry> out;
  GList* features = gst_registry_get_feature_list_by_plugin(
      gst_registry_get(), gst_plugin_get_name(plugin));
  for (GList* item = features; item; item = item->next) {
    if (GST_IS_ELEMENT_FACTORY(item->data))
      out.push_back(entryOf(GST_ELEMENT_FACTORY(item->data)));
  }
  gst_plugin_feature_list_free(features);
  gst_object_unref(plugin);
  if (out.empty())
    return std::string("The module did not register any element factories.");
  std::sort(out.begin(), out.end(),
            [](const auto& a, const auto& b) { return a.factory < b.factory; });
  return out;
}

void refresh() { gst_update_registry(); }

model::VersionInfo version() {
  guint major, minor, micro, nano;
  gst_version(&major, &minor, &micro, &nano);
  model::VersionInfo v;
  v.gstreamer = {std::to_string(major) + "." + std::to_string(minor) + "." +
                     std::to_string(micro),
                 static_cast<int>(major), static_cast<int>(minor),
                 static_cast<int>(micro)};
  const auto all = factories();
  for (const auto& e : all) v.nvidia.elements += e.nvidia ? 1 : 0;
  v.nvidia.present = v.nvidia.elements > 0;
  GList* plugins = gst_registry_get_plugin_list(gst_registry_get());
  v.plugins.count = static_cast<int>(g_list_length(plugins));
  gst_plugin_list_free(plugins);
  v.plugins.elements = static_cast<int>(all.size());
  return v;
}

}  // namespace gps::gst
