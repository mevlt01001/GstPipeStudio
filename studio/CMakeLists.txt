# The studio: everything the program does, whatever face asks for it (the window, the terminal, an AI agent). Qt
# Core/Gui/Network, no widgets; native GStreamer only inside gstreamer/native. Every part uses what is inside it and
# its ancestors' base/ (scripts/check_architecture.py).
if(TARGET gps_application)
    return()
endif()

find_package(Qt6 REQUIRED COMPONENTS Gui Network)
set(CMAKE_AUTOMOC ON)
add_subdirectory(${GPS_ROOT}/external/quickjs ${CMAKE_BINARY_DIR}/external/quickjs)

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


add_subdirectory(base)
add_subdirectory(gstreamer)
add_subdirectory(templates)
add_subdirectory(plugins)
add_subdirectory(export)
add_subdirectory(documents)
add_subdirectory(agents)

# The studio's own code: what every document of the process shares (AppServices).
gps_component(gps_studio QT DEPS gps_studio_base_mcpaudit gps_studio_base_diagnosticlog gps_studio_base_saveresult gps_studio_base_projectfile gps_studio_base_versionhistory gps_studio_base_savetarget gps_studio_documents_backup_service gps_studio_base_componentprovider gps_studio_templates gps_studio_plugins gps_studio_base_helperclient gps_studio_base_factorycatalog gps_studio_base_documenttiming gps_studio_gstreamer_check gps_studio_base_viewpreferences Qt6::Gui Qt6::Network)
target_compile_definitions(gps_studio PRIVATE GPS_ELEMENT_SDK_BUILD_DIR="${GPS_ELEMENT_SDK_BUILD_DIR}")

gps_node(gps_application gps_studio gps_studio_base gps_studio_gstreamer_check gps_studio_templates
         gps_studio_plugins gps_studio_plugins_base_spec gps_studio_plugins_scaffold
         gps_studio_plugins_toolchain gps_studio_export gps_studio_export_modulename
         gps_studio_export_base_contracts gps_studio_documents gps_studio_documents_document
         gps_studio_documents_backup gps_studio_documents_backup_service gps_studio_agents
         gps_studio_agents_base_contracts gps_studio_agents_bridge gps_studio_agents_clients
         gps_studio_gstreamer_check_startup)
add_library(GstPipeStudio::Application ALIAS gps_application)
