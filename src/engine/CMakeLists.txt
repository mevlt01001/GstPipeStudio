if(NOT TARGET gps_engine_contracts)
    add_library(gps_engine_contracts INTERFACE)
    target_include_directories(gps_engine_contracts INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/contracts)
    target_link_libraries(gps_engine_contracts INTERFACE gps_core_contracts gps_pipeline)
    add_library(GstPipeStudio::EngineContracts ALIAS gps_engine_contracts)
endif()

find_package(PkgConfig REQUIRED)
pkg_check_modules(GST REQUIRED IMPORTED_TARGET GLOBAL gstreamer-1.0>=1.16 gstreamer-base-1.0>=1.16)

# GStreamer, no Qt (docs/architecture/components.md, 4): one folder per component, a mainlib per node.
add_subdirectory(gst)
add_subdirectory(inspector)
add_subdirectory(builder)
add_subdirectory(run)
add_subdirectory(gst_engine)
add_subdirectory(importer)
gps_node(gps_gstengine gps_engine_contracts gps_engine_gst gps_engine_inspector gps_engine_builder gps_engine_run
         gps_engine_gst_engine gps_engine_importer)
add_library(GstPipeStudio::GstEngine ALIAS gps_gstengine)
