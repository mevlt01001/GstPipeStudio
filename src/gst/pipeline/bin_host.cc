// bin_host.cc – see bin_host.h.
// SPDX-License-Identifier: MIT
#include "gst/pipeline/bin_host.h"

#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "gst/base/gst.h"  // IWYU pragma: keep (GStreamer itself)
#include "gst/pipeline/inbin.h"
#include "gst/pipeline/pipeline.h"
#include "gst/value/value.h"
#include "model/plan/plan.h"

GST_DEBUG_CATEGORY_STATIC(gps_bin_host);
#define GST_CAT_DEFAULT gps_bin_host

namespace gps::gst {
namespace {

struct Slot {
  guint id;
  model::Plan::Param param;
};

struct Definition {  // made once per element type, kept for the life of the
                     // process like the type
  BinDefinition bin;
  std::vector<Slot> slots;
};

struct HostClass {
  GstBinClass parent;
  Definition* definition;
};

struct Host {
  GstBin parent;
  InBin* built;
  std::string* error;  // why the plan could not be built; the element then
                       // refuses NULL -> READY
};

// GStreamer holds a lock while it loads a plugin: loading another one then
// would wait for itself for ever.
thread_local bool t_loading = false;

gpointer g_parent_class =
    nullptr;  // GstBin's class: the parent of every type made here

Definition* DefinitionOf(GObject* object) {
  return reinterpret_cast<HostClass*>(G_OBJECT_GET_CLASS(object))->definition;
}

// GLib's rule for a property name: a letter, then letters, digits, '-' or '_'.
bool ValidPropertyName(const std::string& name) {
  if (name.empty() || !g_ascii_isalpha(name[0])) return false;
  for (char c : name) {
    if (!g_ascii_isalnum(c) && c != '-' && c != '_') return false;
  }
  return true;
}

// The target element's property spec, or null. Loads the target's plugin if
// that is possible now.
GParamSpec* TargetSpec(const model::Plan& plan,
                       const model::Plan::Param& param) {
  const model::Plan::Element* element = plan.Find(param.element);
  GstElementFactory* factory =
      element ? gst_element_factory_find(element->factory.c_str()) : nullptr;
  if (!factory) return nullptr;
  if (t_loading &&
      !gst_element_factory_get_element_type(factory)) {  // not loaded yet
    gst_object_unref(factory);
    return nullptr;
  }
  GstPluginFeature* loaded =
      gst_plugin_feature_load(GST_PLUGIN_FEATURE(factory));
  gst_object_unref(factory);
  if (!loaded) return nullptr;
  gpointer klass = g_type_class_ref(
      gst_element_factory_get_element_type(GST_ELEMENT_FACTORY(loaded)));
  GParamSpec* spec = g_object_class_find_property(G_OBJECT_CLASS(klass),
                                                  param.property.c_str());
  g_type_class_unref(
      klass);  // the class stays for the process, so does the spec
  gst_object_unref(loaded);
  return spec;
}

const Slot* SlotOf(GObject* object, guint id) {
  for (const Slot& s : DefinitionOf(object)->slots) {
    if (s.id == id) return &s;
  }
  return nullptr;
}

void SetProp(GObject* object, guint id, const GValue* value, GParamSpec*) {
  const Slot* slot = SlotOf(object, id);
  GstElement* child =
      slot ? gst_bin_get_by_name(GST_BIN(object), slot->param.element.c_str())
           : nullptr;
  if (!child) return;
  gchar* text = G_VALUE_HOLDS_STRING(value) ? g_value_dup_string(value)
                                            : gst_value_serialize(value);
  // The same check as a run: the target's own spec decides (gst.value).
  if (auto bad =
          SetProperty(G_OBJECT(child), slot->param.property, text ? text : "",
                      slot->param.element + "." + slot->param.property)) {
    GST_WARNING_OBJECT(object, "parameter %s: %s", slot->param.name.c_str(),
                       bad->c_str());
  }
  g_free(text);
  gst_object_unref(child);
}

void GetProp(GObject* object, guint id, GValue* value, GParamSpec*) {
  const Slot* slot = SlotOf(object, id);
  GstElement* child =
      slot ? gst_bin_get_by_name(GST_BIN(object), slot->param.element.c_str())
           : nullptr;
  GParamSpec* target =
      child ? g_object_class_find_property(G_OBJECT_GET_CLASS(child),
                                           slot->param.property.c_str())
            : nullptr;
  if (target && (target->flags & G_PARAM_READABLE)) {
    GValue current = G_VALUE_INIT;
    g_value_init(&current, target->value_type);
    g_object_get_property(G_OBJECT(child), slot->param.property.c_str(),
                          &current);
    if (G_VALUE_TYPE(&current) == G_VALUE_TYPE(value)) {
      g_value_copy(&current, value);
    } else {
      g_value_take_string(
          value,
          gst_value_serialize(
              &current));  // a string parameter standing in for another type
    }
    g_value_unset(&current);
  }
  if (child) gst_object_unref(child);
}

GstStateChangeReturn ChangeState(GstElement* element,
                                 GstStateChange transition) {
  Host* self = reinterpret_cast<Host*>(element);
  if (transition == GST_STATE_CHANGE_NULL_TO_READY && !self->error->empty()) {
    GST_ELEMENT_ERROR(element, CORE, FAILED, ("%s", self->error->c_str()),
                      (nullptr));
    return GST_STATE_CHANGE_FAILURE;
  }
  return GST_ELEMENT_CLASS(g_parent_class)->change_state(element, transition);
}

void DisposeHost(GObject* object) {
  Host* self = reinterpret_cast<Host*>(object);
  delete self
      ->built;  // disconnects its pad handlers while the children still exist
  self->built = nullptr;
  G_OBJECT_CLASS(g_parent_class)->dispose(object);
}

void FinalizeHost(GObject* object) {
  Host* self = reinterpret_cast<Host*>(object);
  delete self->error;
  G_OBJECT_CLASS(g_parent_class)->finalize(object);
}

void ClassInit(gpointer g_class, gpointer data) {
  HostClass* klass = static_cast<HostClass*>(g_class);
  Definition* d = static_cast<Definition*>(data);
  klass->definition = d;
  g_parent_class = g_type_class_peek_parent(g_class);
  GObjectClass* object = G_OBJECT_CLASS(g_class);
  object->set_property = SetProp;
  object->get_property = GetProp;
  object->dispose = DisposeHost;
  object->finalize = FinalizeHost;
  GST_ELEMENT_CLASS(g_class)->change_state = ChangeState;
  gst_element_class_set_metadata(GST_ELEMENT_CLASS(g_class),
                                 d->bin.long_name.c_str(), "Generic/Bin",
                                 d->bin.description.c_str(), "GstPipeStudio");
  for (const BinDefinition::PadTemplate& p : d->bin.pads) {
    GstCaps* caps = gst_caps_from_string(p.caps.c_str());
    if (!caps) caps = gst_caps_new_any();
    gst_element_class_add_pad_template(
        GST_ELEMENT_CLASS(g_class),
        gst_pad_template_new(p.name.c_str(),
                             p.is_src ? GST_PAD_SRC : GST_PAD_SINK,
                             GST_PAD_ALWAYS, caps));
    gst_caps_unref(caps);
  }
  guint id = 1;
  for (const model::Plan::Param& p : d->bin.plan.params) {
    if (!ValidPropertyName(p.name) ||
        g_object_class_find_property(object, p.name.c_str())) {
      GST_WARNING(
          "parameter '%s' skipped: not a property name, or the bin has it "
          "already",
          p.name.c_str());
      continue;
    }
    g_object_class_install_property(
        object, id,
        CloneSpec(p.name, p.element + "." + p.property + ": ",
                  TargetSpec(d->bin.plan, p)));
    d->slots.push_back({id++, p});
  }
}

void InstanceInit(GTypeInstance* instance, gpointer g_class) {
  Host* self = reinterpret_cast<Host*>(instance);
  self->error = new std::string;
  self->built = nullptr;
  const Definition* d = static_cast<HostClass*>(g_class)->definition;
  if (d->bin.prepare) d->bin.prepare();
  auto built =
      InBin::Build(GST_BIN(self), d->bin.plan, [self](const std::string& line) {
        GST_DEBUG_OBJECT(self, "%s", line.c_str());
      });
  if (auto* error = std::get_if<BuildError>(&built)) {
    *self->error = error->message;
    // It has no pads then: whoever links it is told only that this cannot be.
    g_printerr("%s: %s\n", d->bin.name.c_str(), error->message.c_str());
  } else {
    self->built = std::get<std::unique_ptr<InBin>>(built).release();
  }
}

PluginInit g_init = nullptr;

gboolean InitPlugin(GstPlugin* plugin) {
  GST_DEBUG_CATEGORY_INIT(gps_bin_host, "gpsconf", 0,
                          "GstPipeStudio plans as elements");
  PluginLoad load(plugin);
  t_loading = true;
  if (g_init) g_init(load);
  t_loading = false;
  return TRUE;
}

}  // namespace

void PluginLoad::DependOnFiles(const std::string& path_variable,
                               const std::string& suffix) {
  gst_plugin_add_dependency_simple(
      static_cast<GstPlugin*>(plugin_), path_variable.c_str(), nullptr,
      suffix.c_str(), GST_PLUGIN_DEPENDENCY_FLAG_FILE_NAME_IS_SUFFIX);
}

std::optional<std::string> PluginLoad::Define(const BinDefinition& definition) {
  std::string type = definition.type;
  for (char& c : type) {
    if (!g_ascii_isalnum(c) && c != '_' && c != '-') c = '_';
  }
  if (g_type_from_name(type.c_str())) {
    return "element '" + definition.name + "' is already defined";
  }
  GTypeInfo info = {};
  info.class_size = sizeof(HostClass);
  info.class_init = ClassInit;
  info.class_data =
      new Definition{definition, {}};  // lives as long as the type: the process
  info.instance_size = sizeof(Host);
  info.instance_init = InstanceInit;
  const GType gtype = g_type_register_static(GST_TYPE_BIN, type.c_str(), &info,
                                             static_cast<GTypeFlags>(0));
  if (!gst_element_register(static_cast<GstPlugin*>(plugin_),
                            definition.name.c_str(), GST_RANK_NONE, gtype)) {
    return "could not register element '" + definition.name + "'";
  }
  return std::nullopt;
}

void PluginLoad::Warn(const std::string& text) {
  GST_WARNING("%s", text.c_str());
}

const void* PluginDescription(const char* name, const char* description,
                              const char* version, PluginInit init) {
  g_init = init;
  static GstPluginDesc desc{GST_VERSION_MAJOR,
                            GST_VERSION_MINOR,
                            name,
                            description,
                            InitPlugin,
                            version,
                            "MIT/X11",
                            "gstpipestudio",
                            "gstpipestudio",
                            "https://github.com/mevlt01001/GstPipeStudio",
                            nullptr,
                            {}};
  return &desc;
}

}  // namespace gps::gst
