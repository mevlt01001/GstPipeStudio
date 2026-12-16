// bin_host.h – makes plans GStreamer elements of a plugin: one GstBin subclass
// per plan; no GStreamer header, so the plugin's gate stays GStreamer-free.
// Secret (C3, BinHost): GObject classes and properties, the plugin's
// description and its file dependency. Each element builds its children and
// ghost pads when it is made (so gst-inspect-1.0 sees them) and refuses NULL ->
// READY with the reason when its plan could not be built. Its parameters are
// properties typed like their targets (gst.value::CloneSpec; plain strings when
// the plugin is loaded by its file name) and still reach the inner element once
// it plays. Only plugins use it: the gstgpsconf gate and packaged pipelines
// (step 1 decision 3).
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_GST_PIPELINE_BIN_HOST_H_
#define GPS_V3_GST_PIPELINE_BIN_HOST_H_

#include <optional>
#include <string>
#include <vector>

#include "model/plan/plan.h"

namespace gps::gst {

struct BinDefinition {
  std::string name;       // the element's name: "demo"
  std::string type;       // its GType's name, one in the whole process
  std::string long_name;  // shown by gst-inspect-1.0: the document's own name
  std::string description;
  model::Plan plan;
  struct PadTemplate {  // of a pad its free pads always give it:
                        // model::OpenName
    std::string name;
    bool is_src = false;
    std::string caps;
  };
  std::vector<PadTemplate>
      pads;  // for gst-inspect-1.0 and those who link it; may be left out
  void (*prepare)() = nullptr;  // called before an element is built; a plugin's
                                // init must not load other plugins, this may
};

// What a plugin's init gets: where it defines its elements. Lives during the
// init call only.
class PluginLoad {
 public:
  explicit PluginLoad(void* plugin) : plugin_(plugin) {}
  // GStreamer scans the plugin again when a file ending with suffix appears in
  // or leaves a folder of the variable.
  void DependOnFiles(const std::string& path_variable,
                     const std::string& suffix);
  std::optional<std::string> define(
      const BinDefinition&
          definition);                 // why not, when it cannot be an element
  void warn(const std::string& text);  // on GStreamer's debug log

 private:
  void* plugin_;
};

using PluginInit = void (*)(PluginLoad&);

// The plugin's description for GStreamer's loader; one plugin per shared
// library.
const void* PluginDescription(const char* name, const char* description,
                              const char* version, PluginInit init);

}  // namespace gps::gst

// In the plugin's one source file: GPS_GST_PLUGIN(gpsconf, "...", "3.0", load)
// for libgstgpsconf.so.
#define GPS_GST_PLUGIN(name, description, version, init)                     \
  extern "C" __attribute__((visibility("default"))) const void*              \
  gst_plugin_##name##_get_desc() {                                           \
    return ::gps::gst::PluginDescription(#name, description, version, init); \
  }

#endif  // GPS_V3_GST_PIPELINE_BIN_HOST_H_
