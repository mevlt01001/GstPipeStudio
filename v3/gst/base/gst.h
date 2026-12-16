// gst.h – how v3 talks to the GStreamer and GLib C API, for gst.* modules only.
// Secret (C1): version differences (1.20 and later), reference and GError
// ownership.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_GST_BASE_GST_H_
#define GPS_V3_GST_BASE_GST_H_

#include <string>

#include <gst/gst.h>

namespace gps::gst {

// The text of a g_malloc'ed string, freed; "" for nullptr.
std::string Take(gchar* text);
// "Resource not found." plus the last line of the debug text ("No such file or
// directory").
std::string ErrorText(const GError* error, const gchar* debug);
// A new Request pad by its exact name or its template name.
GstPad* RequestPad(GstElement* element, const std::string& name);
// Reads a value text with the property's own spec where GStreamer can (arrays
// and the like).
bool Deserialize(GValue* value, const std::string& text, GParamSpec* spec);

}  // namespace gps::gst

#endif  // GPS_V3_GST_BASE_GST_H_
