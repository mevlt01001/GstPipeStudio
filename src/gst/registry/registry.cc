// registry.cc – see registry.h.
// SPDX-License-Identifier: MIT
#include "gst/registry/registry.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <variant>
#include <vector>

#include "gst/base/gst.h"
#include "gst/value/value.h"
#include "model/catalog/catalog.h"
#include "nvidia/badge/badge.h"
#include "os/packages/packages.h"

namespace gps::gst {
namespace {

std::string Text(const char* t) { return t ? t : ""; }

// GObject's, GstObject's and GstPad's own properties (name, parent, direction,
// ...) are not the plan's business.
bool OwnedByBase(GParamSpec* spec) {
  return spec->owner_type == G_TYPE_OBJECT ||
         spec->owner_type == GST_TYPE_OBJECT ||
         spec->owner_type == GST_TYPE_PAD;
}

std::vector<model::PropertyInfo> ClassProperties(GObjectClass* klass) {
  guint n = 0;
  GParamSpec** specs = g_object_class_list_properties(klass, &n);
  std::vector<model::PropertyInfo> out;
  for (guint i = 0; i < n; ++i) {
    if (!OwnedByBase(specs[i])) out.push_back(Describe(specs[i]));
  }
  g_free(specs);
  std::sort(out.begin(), out.end(),
            [](const auto& a, const auto& b) { return a.name < b.name; });
  return out;
}

model::FactoryEntry EntryOf(GstElementFactory* factory) {
  model::FactoryEntry e;
  GstPluginFeature* feature = GST_PLUGIN_FEATURE(factory);
  e.factory = gst_plugin_feature_get_name(feature);
  e.plugin = Text(gst_plugin_feature_get_plugin_name(feature));
  e.rank = static_cast<int>(gst_plugin_feature_get_rank(feature));
  e.klass = Text(
      gst_element_factory_get_metadata(factory, GST_ELEMENT_METADATA_KLASS));
  e.long_name = Text(
      gst_element_factory_get_metadata(factory, GST_ELEMENT_METADATA_LONGNAME));
  bool has_sink = false, has_src = false;
  for (const GList* t = gst_element_factory_get_static_pad_templates(factory);
       t; t = t->next) {
    const auto* tmpl = static_cast<const GstStaticPadTemplate*>(t->data);
    const bool sink = tmpl->direction == GST_PAD_SINK;
    (sink ? has_sink : has_src) = true;
    switch (tmpl->presence) {
      case GST_PAD_ALWAYS:
        (sink ? e.has_always_sink : e.has_always_src) = true;
        break;
      case GST_PAD_SOMETIMES:
        (sink ? e.has_sometimes_sink : e.has_sometimes_src) = true;
        break;
      case GST_PAD_REQUEST:
        (sink ? e.has_request_sink : e.has_request_src) = true;
        break;
    }
  }
  e.is_source = !has_sink;  // the role, decided here only
  e.is_sink = has_sink && !has_src;
  e.nvidia = nvidia::Badge(e.plugin, e.factory);
  return e;
}

model::PadTemplateInfo TemplateOf(const GstStaticPadTemplate* stat,
                                  GstElementClass* klass) {
  model::PadTemplateInfo t;
  t.name = stat->name_template;
  t.is_src = stat->direction == GST_PAD_SRC;
  t.presence = PresenceOf(stat->presence);
  GstPadTemplate* tmpl =
      gst_element_class_get_pad_template(klass, stat->name_template);
  GstCaps* caps =
      tmpl ? gst_pad_template_get_caps(tmpl)
           : gst_static_caps_get(
                 &const_cast<GstStaticPadTemplate*>(stat)->static_caps);
  t.caps = Take(gst_caps_to_string(caps));
  t.structures = Structures(caps);
  gst_caps_unref(caps);
  if (tmpl) {
    GType pad_type = G_TYPE_NONE;
    g_object_get(tmpl, "gtype", &pad_type, NULL);
    if (pad_type != G_TYPE_NONE) {
      gpointer pad_class = g_type_class_ref(pad_type);
      t.pad_properties = ClassProperties(G_OBJECT_CLASS(pad_class));
      g_type_class_unref(pad_class);
    }
  }
  return t;
}

}  // namespace

std::vector<model::FactoryEntry> Factories() {
  std::vector<model::FactoryEntry> out;
  GList* all = gst_registry_get_feature_list(gst_registry_get(),
                                             GST_TYPE_ELEMENT_FACTORY);
  for (GList* l = all; l; l = l->next) {
    out.push_back(EntryOf(GST_ELEMENT_FACTORY(l->data)));
  }
  gst_plugin_feature_list_free(all);
  std::sort(out.begin(), out.end(),
            [](const auto& a, const auto& b) { return a.factory < b.factory; });
  return out;
}

std::vector<os::Absent> NotInstalled(
    const std::vector<std::string>& factories) {
  std::vector<std::string> installed;
  GList* all = gst_registry_get_feature_list(gst_registry_get(),
                                             GST_TYPE_ELEMENT_FACTORY);
  for (const GList* l = all; l; l = l->next) {
    installed.emplace_back(
        gst_plugin_feature_get_name(GST_PLUGIN_FEATURE(l->data)));
  }
  gst_plugin_feature_list_free(all);
  return os::NotInstalled(factories, installed);
}

std::variant<model::FactoryInfo, std::string> Factory(const std::string& name) {
  GstElementFactory* found = gst_element_factory_find(name.c_str());
  if (!found) return os::Say(NotInstalled({name}));
  GstPluginFeature* loaded = gst_plugin_feature_load(GST_PLUGIN_FEATURE(found));
  gst_object_unref(found);
  if (!loaded) {
    return "unable to load the plugin of element '" + name +
           "', its libraries may be missing";
  }
  GstElementFactory* f = GST_ELEMENT_FACTORY(loaded);
  gpointer klass = g_type_class_ref(gst_element_factory_get_element_type(f));
  model::FactoryInfo info;
  info.entry = EntryOf(f);
  info.description = Text(
      gst_element_factory_get_metadata(f, GST_ELEMENT_METADATA_DESCRIPTION));
  info.author =
      Text(gst_element_factory_get_metadata(f, GST_ELEMENT_METADATA_AUTHOR));
  for (const GList* t = gst_element_factory_get_static_pad_templates(f); t;
       t = t->next) {
    info.pad_templates.push_back(
        TemplateOf(static_cast<const GstStaticPadTemplate*>(t->data),
                   GST_ELEMENT_CLASS(klass)));
  }
  info.properties = ClassProperties(G_OBJECT_CLASS(klass));
  g_type_class_unref(klass);
  gst_object_unref(loaded);
  return info;
}

std::variant<std::vector<std::string>, std::string> Compatible(
    const std::string& caps_text) {
  GstCaps* caps = nullptr;
  if (!caps_text.empty()) {
    caps = gst_caps_from_string(caps_text.c_str());
    if (!caps) return "the caps text cannot be read: '" + caps_text + "'";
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
  for (GList* l = fit; l; l = l->next) {
    out.push_back(gst_plugin_feature_get_name(GST_PLUGIN_FEATURE(l->data)));
  }
  gst_plugin_feature_list_free(fit);
  return out;
}

std::variant<std::vector<model::FactoryEntry>, std::string> PluginFile(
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
    if (GST_IS_ELEMENT_FACTORY(item->data)) {
      out.push_back(EntryOf(GST_ELEMENT_FACTORY(item->data)));
    }
  }
  gst_plugin_feature_list_free(features);
  gst_object_unref(plugin);
  if (out.empty()) {
    return std::string("The module did not register any element factories.");
  }
  std::sort(out.begin(), out.end(),
            [](const auto& a, const auto& b) { return a.factory < b.factory; });
  return out;
}

void Refresh() { gst_update_registry(); }

model::VersionInfo Version() {
  guint major, minor, micro, nano;
  gst_version(&major, &minor, &micro, &nano);
  model::VersionInfo v;
  v.gstreamer = {std::to_string(major) + "." + std::to_string(minor) + "." +
                     std::to_string(micro),
                 static_cast<int>(major), static_cast<int>(minor),
                 static_cast<int>(micro)};
  const auto all = Factories();
  for (const auto& e : all) v.nvidia.elements += e.nvidia ? 1 : 0;
  v.nvidia.present = v.nvidia.elements > 0;
  GList* plugins = gst_registry_get_plugin_list(gst_registry_get());
  v.plugins.count = static_cast<int>(g_list_length(plugins));
  gst_plugin_list_free(plugins);
  v.plugins.elements = static_cast<int>(all.size());
  return v;
}

}  // namespace gps::gst
