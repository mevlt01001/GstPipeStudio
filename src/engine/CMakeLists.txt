if(NOT TARGET gps_engine_contracts)
    add_library(gps_engine_contracts INTERFACE)
    target_include_directories(gps_engine_contracts INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/contracts)
    target_link_libraries(gps_engine_contracts INTERFACE gps_core_contracts gps_pipeline)
    add_library(GstPipeStudio::EngineContracts ALIAS gps_engine_contracts)
endif()

find_package(PkgConfig REQUIRED)
pkg_check_modules(GST REQUIRED IMPORTED_TARGET GLOBAL gstreamer-1.0>=1.16 gstreamer-base-1.0>=1.16)

add_library(gps_gstengine STATIC
    gstwrapper/src/builder.cpp
    gstwrapper/src/gst_element_creator.cpp
    gstwrapper/src/gst_engine.cpp
    gstwrapper/src/nativepad.cpp
    session/src/session.cpp
    inspector/src/inspector.cpp
    importer/src/importer.cpp
    telemetry/src/telemetry.cpp)
target_include_directories(gps_gstengine PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/gstwrapper/include
    ${CMAKE_CURRENT_SOURCE_DIR}/inspector/include
    ${CMAKE_CURRENT_SOURCE_DIR}/session/include
    ${CMAKE_CURRENT_SOURCE_DIR}/importer/include
    ${CMAKE_CURRENT_SOURCE_DIR}/telemetry/include)
target_link_libraries(gps_gstengine PUBLIC gps_engine_contracts PkgConfig::GST)
set_target_properties(gps_gstengine PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_library(GstPipeStudio::GstEngine ALIAS gps_gstengine)
