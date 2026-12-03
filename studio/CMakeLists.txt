# The studio: everything the program does, whatever face asks for it (the window, the terminal, an AI agent). Qt
# Core/Gui/Network, no widgets, no GStreamer. A module uses its own code, its direct children and libraries
# (docs/architecture/modules.md).
if(TARGET gps_application)
    return()
endif()

find_package(Qt6 REQUIRED COMPONENTS Gui Network)
set(CMAKE_AUTOMOC ON)



add_subdirectory(diagnosticlog)
add_subdirectory(viewpreferences)
add_subdirectory(catalog)
add_subdirectory(mcpaudit)
add_subdirectory(projecttarget)
add_subdirectory(backups)
add_subdirectory(gstreamer)
add_subdirectory(templates)
add_subdirectory(plugins)
add_subdirectory(export)
add_subdirectory(documents)
add_subdirectory(agents)

# The studio's own code: what every document of the process shares (AppServices).
gps_component(gps_studio QT DEPS gps_studio_documents gps_studio_mcpaudit gps_studio_diagnosticlog gps_lib_saveresult gps_lib_projectfile gps_lib_versionhistory gps_lib_savetarget gps_studio_projecttarget gps_studio_backups gps_lib_componentprovider gps_studio_templates gps_studio_plugins gps_lib_helperclient gps_studio_catalog gps_lib_documenttiming gps_studio_gstreamer_check gps_studio_viewpreferences Qt6::Gui Qt6::Network)
target_compile_definitions(gps_studio PRIVATE GPS_ELEMENT_SDK_BUILD_DIR="${GPS_ELEMENT_SDK_BUILD_DIR}")

gps_node(gps_application gps_studio gps_studio_diagnosticlog gps_studio_viewpreferences gps_studio_catalog
         gps_studio_mcpaudit gps_studio_projecttarget gps_lib_notice gps_lib_buildinfo gps_lib_canvasmetrics
         gps_lib_elementview gps_lib_elementedit gps_lib_layout gps_lib_settings gps_lib_documenttiming
         gps_lib_supportreport gps_lib_contract gps_lib_apppaths gps_lib_pluginpaths gps_lib_helperclient
         gps_lib_projectfile gps_lib_versionhistory gps_lib_saveresult gps_lib_savetarget gps_lib_componentprovider
         gps_studio_gstreamer_check gps_studio_templates
         gps_studio_plugins gps_lib_pluginspec gps_studio_plugins_scaffold
         gps_studio_plugins_toolchain gps_studio_export gps_studio_export_modulename
         gps_studio_documents gps_studio_documents_document
         gps_studio_documents_backup gps_studio_backups gps_studio_agents
         gps_studio_agents_base_contracts gps_studio_agents_bridge gps_studio_agents_clients
         gps_studio_gstreamer_check_startup)
add_library(GstPipeStudio::Application ALIAS gps_application)
