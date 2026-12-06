# GStreamer in this process, Qt-free: what the registry knows (inspect/), a launch text read in (import/), a Graph
# built into a GstBin (build/), live samples of a run (telemetry/). Its own code checks a Graph once (update) and
# plays it (run), and is the execution backend of gps-update.
if(NOT TARGET PkgConfig::GST)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(GST REQUIRED IMPORTED_TARGET GLOBAL gstreamer-1.0>=1.16 gstreamer-base-1.0>=1.16)
endif()

add_subdirectory(log)
add_subdirectory(terms)
add_subdirectory(inspect)
add_subdirectory(import)
add_subdirectory(build)

# Its face (gstreamer.h) shows inspect/, import/ and build/; telemetry/ is used by its own code only.
gps_component(gps_gstreamer DEPS gps_gstreamer_log gps_gstreamer_inspect gps_gstreamer_import gps_gstreamer_build gps_pipeline_pipeline gps_pipeline_runtime gps_gstreamer_terms PkgConfig::GST PARTS telemetry)
add_library(GstPipeStudio::GStreamer ALIAS gps_gstreamer)
