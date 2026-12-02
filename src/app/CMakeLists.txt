if(TARGET gps_application)
    return()
endif()

find_package(Qt6 REQUIRED COMPONENTS Gui Network)
set(CMAKE_AUTOMOC ON)
if(NOT TARGET gps_core_contracts)
    add_subdirectory(${GPS_ROOT}/src/core ${CMAKE_BINARY_DIR}/src/core)
endif()
add_subdirectory(${GPS_ROOT}/external/quickjs ${CMAKE_BINARY_DIR}/external/quickjs)

add_library(gps_app_contracts INTERFACE)
target_include_directories(gps_app_contracts INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/contracts)
target_link_libraries(gps_app_contracts INTERFACE gps_core_contracts gps_pipeline Qt6::Gui)
add_library(GstPipeStudio::AppContracts ALIAS gps_app_contracts)

set(GPS_BUILD_CHANNEL "Development" CACHE STRING "Application identity: Development or Release")
set_property(CACHE GPS_BUILD_CHANNEL PROPERTY STRINGS Development Release)
if(NOT GPS_BUILD_CHANNEL MATCHES "^(Development|Release)$")
    message(FATAL_ERROR "GPS_BUILD_CHANNEL must be Development or Release")
endif()
set(GPS_BUILD_REVISION "" CACHE STRING "Commit identity supplied by CI or container build")
set(GPS_REVISION "${GPS_BUILD_REVISION}")
if(NOT GPS_REVISION)
    execute_process(COMMAND git -c safe.directory=${GPS_ROOT} rev-parse --short HEAD
        WORKING_DIRECTORY ${GPS_ROOT} OUTPUT_VARIABLE GPS_REVISION OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
endif()
if(NOT GPS_REVISION)
    set(GPS_REVISION "unknown")
endif()

# Use cases, Qt Core/Gui/Network, no widgets (docs/architecture/components.md, 5): one folder per component, a mainlib
# per node, each node using only the ones before it.
foreach(node model paths layout settings helpers files components process document compiler mcp sessions)
    add_subdirectory(${node})
endforeach()
gps_node(gps_application gps_app_contracts gps_app_model gps_app_paths gps_app_layout gps_app_settings gps_app_helpers
         gps_app_files gps_app_components gps_app_process gps_app_document gps_app_compiler gps_app_mcp gps_app_sessions)
add_library(GstPipeStudio::Application ALIAS gps_application)
