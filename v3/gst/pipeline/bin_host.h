// bin_host.h – makes plans GStreamer elements of a plugin: one GstBin subclass per plan; no GStreamer header, so the
// plugin's gate stays GStreamer-free.
// Secret (C3, BinHost): GObject classes and properties, the plugin's description and its file dependency. Each
// element builds its children and ghost pads when it is made (so gst-inspect-1.0 sees them) and refuses NULL -> READY
// with the reason when its plan could not be built. Its parameters are properties typed like their targets
// (gst.value::cloneSpec) and still reach the inner element once it plays. Only the gstgpsconf gate and its tests use it
// (step 1 decision 3).
#pragma once

#include <optional>
#include <string>

#include "model/plan/plan.h"

namespace gps::gst {

struct BinDefinition {
    std::string name;      // the element's name: "demo"
    std::string longName;  // shown by gst-inspect-1.0: the document's own name
    std::string source;    // where it came from, for its description: the .conf file
    model::Plan plan;
};

// What a plugin's init gets: where it defines its elements. Lives during the init call only.
class PluginLoad {
public:
    explicit PluginLoad(void* plugin) : plugin_(plugin) {}
    // GStreamer scans the plugin again when a file ending with suffix appears in or leaves a folder of the variable.
    void dependOnFiles(const std::string& pathVariable, const std::string& suffix);
    std::optional<std::string> define(const BinDefinition& definition);  // why not, when it cannot be an element
    void warn(const std::string& text);                                  // on GStreamer's debug log

private:
    void* plugin_;
};

using PluginInit = void (*)(PluginLoad&);

// The plugin's description for GStreamer's loader; one plugin per shared library.
const void* pluginDescription(const char* name, const char* description, const char* version, PluginInit init);

}  // namespace gps::gst

// In the plugin's one source file: GPS_GST_PLUGIN(gpsconf, "...", "3.0", load) for libgstgpsconf.so.
#define GPS_GST_PLUGIN(name, description, version, init)                                                     \
    extern "C" __attribute__((visibility("default"))) const void* gst_plugin_##name##_get_desc() {            \
        return ::gps::gst::pluginDescription(#name, description, version, init);                              \
    }
