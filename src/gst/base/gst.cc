// gst.cc – see gst.h and init.h.
// SPDX-License-Identifier: MIT
#include "gst/base/gst.h"

#include <cstddef>
#include <string>

#include "gst/base/init.h"

namespace gps::gst {

bool Init(int* argc, char*** argv, std::string* error) {
  // As gst-launch does: the GL plugin then tells Xlib that threads use it.
  // Without it two video windows at once crash or hang the process.
  g_setenv("GST_GL_XINITTHREADS", "1", FALSE);
  GError* e = nullptr;
  if (gst_init_check(argc, argv, &e)) return true;
  if (error) *error = e && e->message ? e->message : "no reason given";
  g_clear_error(&e);
  return false;
}

void NameWindows(const std::string& name) {
  g_set_application_name(name.c_str());
}

std::string LibraryVersion() {
  guint major = 0, minor = 0, micro = 0, nano = 0;
  gst_version(&major, &minor, &micro, &nano);
  return std::to_string(major) + "." + std::to_string(minor) + "." +
         std::to_string(micro);
}

void ScanPlugins(const std::string& folder) {
  gst_registry_scan_path(gst_registry_get(), folder.c_str());
}

std::string Take(gchar* text) {
  std::string out = text ? text : "";
  g_free(text);
  return out;
}

std::string ErrorText(const GError* error, const gchar* debug) {
  std::string text =
      error && error->message ? error->message : "unknown problem";
  const std::string detail = debug ? debug : "";
  const size_t nl = detail.rfind('\n');
  if (nl != std::string::npos && nl + 1 < detail.size()) {
    text += " (" + detail.substr(nl + 1) + ")";
  }
  return text;
}

GstPad* RequestPad(GstElement* element, const std::string& name) {
#if GST_CHECK_VERSION(1, 20, 0)
  return gst_element_request_pad_simple(element, name.c_str());
#else
  return gst_element_get_request_pad(element, name.c_str());
#endif
}

bool Deserialize(GValue* value, const std::string& text, GParamSpec* spec) {
#if GST_CHECK_VERSION(1, 20, 0)
  return gst_value_deserialize_with_pspec(value, text.c_str(), spec);
#else
  (void)spec;
  return gst_value_deserialize(value, text.c_str());
#endif
}

}  // namespace gps::gst
