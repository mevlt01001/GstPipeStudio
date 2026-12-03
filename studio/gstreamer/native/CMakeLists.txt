# The native execution backend, Qt-free: it validates or runs an ExecutionPlan in this process with GStreamer. Its
# base/ is what its parts and its users build on (the element registry, building a Graph into a GstBin); session/
# plays a plan once, import/ reads a gst-launch line into a Graph.
find_package(PkgConfig REQUIRED)
pkg_check_modules(GST REQUIRED IMPORTED_TARGET GLOBAL gstreamer-1.0>=1.16 gstreamer-base-1.0>=1.16)

add_subdirectory(base)
add_subdirectory(session)
add_subdirectory(import)

gps_component(gps_studio_gstreamer_native DEPS gps_studio_gstreamer_native_base_contracts gps_studio_gstreamer_native_session gps_base_pipeline PkgConfig::GST)

gps_node(gps_gstengine gps_studio_gstreamer_native gps_studio_gstreamer_native_base gps_studio_gstreamer_native_session gps_studio_gstreamer_native_import)
add_library(GstPipeStudio::GstEngine ALIAS gps_gstengine)
