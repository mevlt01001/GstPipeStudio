// plugin.cc – a GStreamer plugin for the engine's tests: one passthrough
// element, named as the plugin. Built as four modules: sound, with a symbol
// nobody has (GPS_TEST_UNRESOLVED), one that crashes when it is loaded
// (GPS_TEST_CRASH), and one with a second factory (GPS_TEST_TWO). GPS_TEST_NAME
// names the plugin and its factory. at-start=refuses: it does not start, and
// says nothing; at-start=blocks: its start does not come back; at-start=stays:
// it starts, and its stop does not come back.
// SPDX-License-Identifier: MIT
#include <cstdlib>

#include <gst/base/gstbasetransform.h>
#include <gst/gst.h>

extern "C" void gps_symbol_nobody_has();

namespace {

struct Pass {
  GstBaseTransform parent;
  gchar* at_start;
};
struct PassClass {
  GstBaseTransformClass parent;
};
G_DEFINE_TYPE(Pass, pass, GST_TYPE_BASE_TRANSFORM)

void SetAtStart(GObject* object, guint, const GValue* value, GParamSpec*) {
  auto* pass = reinterpret_cast<Pass*>(object);
  g_free(pass->at_start);
  pass->at_start = g_value_dup_string(value);
}

GstStateChangeReturn ChangeState(GstElement* element, GstStateChange change) {
  const char* at_start = reinterpret_cast<Pass*>(element)->at_start;
  if (change == GST_STATE_CHANGE_READY_TO_PAUSED) {
    if (g_strcmp0(at_start, "refuses") == 0) return GST_STATE_CHANGE_FAILURE;
    while (g_strcmp0(at_start, "blocks") == 0) g_usleep(G_USEC_PER_SEC);
  }
  if (change == GST_STATE_CHANGE_PAUSED_TO_READY) {
    while (g_strcmp0(at_start, "stays") == 0) g_usleep(G_USEC_PER_SEC);
  }
  return GST_ELEMENT_CLASS(pass_parent_class)->change_state(element, change);
}

void pass_class_init(PassClass* klass) {
  G_OBJECT_CLASS(klass)->set_property = SetAtStart;
  g_object_class_install_property(
      G_OBJECT_CLASS(klass), 1,
      g_param_spec_string(
          "at-start", "At start", "What its start does", "",
          static_cast<GParamFlags>(G_PARAM_WRITABLE | G_PARAM_STATIC_STRINGS)));
  GST_ELEMENT_CLASS(klass)->change_state = ChangeState;
  GstElementClass* element = GST_ELEMENT_CLASS(klass);
  GstCaps* any = gst_caps_new_any();
  gst_element_class_add_pad_template(
      element, gst_pad_template_new("sink", GST_PAD_SINK, GST_PAD_ALWAYS, any));
  gst_element_class_add_pad_template(
      element, gst_pad_template_new("src", GST_PAD_SRC, GST_PAD_ALWAYS, any));
  gst_caps_unref(any);
  gst_element_class_set_static_metadata(element, "Test passthrough", "Filter",
                                        "Passes everything",
                                        "GstPipeStudio tests");
  GST_BASE_TRANSFORM_CLASS(klass)->passthrough_on_same_caps = TRUE;
}

void pass_init(Pass*) {
#ifdef GPS_TEST_UNRESOLVED
  gps_symbol_nobody_has();  // reached only when an element is made: loading
                            // alone must find that it is missing
#endif
}

gboolean Init(GstPlugin* plugin) {
#ifdef GPS_TEST_CRASH
  std::abort();
#endif
#ifdef GPS_TEST_TWO
  if (!gst_element_register(plugin, G_STRINGIFY(GPS_TEST_NAME) "_more",
                            GST_RANK_NONE, pass_get_type())) {
    return FALSE;
  }
#endif
  return gst_element_register(plugin, G_STRINGIFY(GPS_TEST_NAME), GST_RANK_NONE,
                              pass_get_type());
}

}  // namespace

#define PACKAGE "gps-tests"
GST_PLUGIN_DEFINE(GST_VERSION_MAJOR, GST_VERSION_MINOR, GPS_TEST_NAME,
                  "GstPipeStudio test plugin", Init, "1", "LGPL", PACKAGE,
                  "tests")
