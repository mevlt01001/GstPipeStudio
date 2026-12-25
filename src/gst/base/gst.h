// gst.h – how the program talks to the GStreamer and GLib C API, for gst.*
// modules only.
// Secret: version differences (1.20 and later), reference and GError ownership.
// SPDX-License-Identifier: MIT
#ifndef GPS_GST_BASE_GST_H_
#define GPS_GST_BASE_GST_H_

#include <string>
#include <vector>

#include <gst/gst.h>

namespace gps::gst {

// The text of a g_malloc'ed string, freed; "" for nullptr.
std::string Take(gchar* text);
// "Resource not found." plus the last line of the debug text ("No such file or
// directory").
std::string ErrorText(const GError* error, const gchar* debug);
// A new Request pad by its exact name or its template name.
GstPad* RequestPad(GstElement* element, const std::string& name);
// The element's pads of one direction now, in the order they were made; each is
// a reference of the caller's.
std::vector<GstPad*> PadsOf(GstElement* element,
                            GList* GstElement::* direction);
// What a pad is linked to, a reference; null: nothing. The own pads of the bins
// that is_only_around names are only on the way there.
GstPad* PeerOf(GstPad* pad, bool (*is_only_around)(GstElement* bin));
// Reads a value text with the property's own spec where GStreamer can (arrays
// and the like).
bool Deserialize(GValue* value, const std::string& text, GParamSpec* spec);

}  // namespace gps::gst

#endif  // GPS_GST_BASE_GST_H_
