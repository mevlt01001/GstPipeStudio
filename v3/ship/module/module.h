// module.h – a packaged pipeline: one shared library that is both a C module and a GStreamer plugin.
// Secret (C53): how the runtime's C calls (sdk/runtime's abi.h) drive a live pipeline: threads, locks, what a stop and
// a new start are; and how the same pipeline is an element. This header is all the source ship.package writes needs, so
// it includes nothing.
#pragma once

namespace gps::ship {

// Both read the module's own texts: its manifest (ship.manifest) and its plan (wire).
const void* moduleFace(const char* manifest, const char* plan);  // GpsPipelineModuleV1; null: the texts are broken
const void* pluginFace(const char* manifest, const char* plan);  // GstPluginDesc; the same

}  // namespace gps::ship

// The module's whole source, once per shared library: lib<name>.so. The names of both functions are their finders':
// gps::runtime::Pipeline::open and GStreamer's plugin loader.
#define GPS_PACKAGED_PIPELINE(name, manifest, plan)                                                                  \
    extern "C" __attribute__((visibility("default"))) const void* gps_pipeline_get_module_v1() {                     \
        return ::gps::ship::moduleFace(manifest, plan);                                                              \
    }                                                                                                                \
    extern "C" __attribute__((visibility("default"))) const void* gst_plugin_##name##_get_desc() {                   \
        return ::gps::ship::pluginFace(manifest, plan);                                                              \
    }
