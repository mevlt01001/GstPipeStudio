# The studio: everything the program does, whatever face asks for it (the window, the terminal, an AI agent). Qt
# Core/Gui/Network, no widgets, no GStreamer. A module uses its own code, its direct children and libraries
# (docs/architecture/modules.md).
if(TARGET gps_application)
    return()
endif()

find_package(Qt6 REQUIRED COMPONENTS Gui Network)
set(CMAKE_AUTOMOC ON)



add_subdirectory(pluginstore)
add_subdirectory(pluginpaths)
add_subdirectory(pipelineexport)
add_subdirectory(elementcatalog)
add_subdirectory(boxplacement)
add_subdirectory(helperclient)
add_subdirectory(documenttiming)
add_subdirectory(backupstore)
add_subdirectory(templatestore)
add_subdirectory(mcptool)
add_subdirectory(diagnosticlog)
add_subdirectory(viewpreferences)
add_subdirectory(catalog)
add_subdirectory(projecttarget)
add_subdirectory(backups)
add_subdirectory(environment)
add_subdirectory(templates)
add_subdirectory(plugins)
add_subdirectory(export)
add_subdirectory(documents)
add_subdirectory(agents)

# The studio's own code: what every document of the process shares (AppServices).
gps_component(gps_studio QT DEPS gps_pipeline_runtime gps_studio_documents gps_studio_agents gps_studio_export gps_studio_diagnosticlog gps_vocabulary_files_saveresult gps_vocabulary_files_projectfile gps_vocabulary_files_versionhistory gps_vocabulary_files_savetarget gps_studio_projecttarget gps_studio_backups gps_vocabulary_components_componentprovider gps_studio_templates gps_studio_plugins gps_studio_helperclient gps_studio_catalog gps_studio_documenttiming gps_studio_environment gps_studio_viewpreferences Qt6::Gui Qt6::Network)
target_compile_definitions(gps_studio PRIVATE GPS_ELEMENT_SDK_BUILD_DIR="${GPS_ELEMENT_SDK_BUILD_DIR}")

gps_node(gps_application gps_studio gps_studio_diagnosticlog gps_studio_viewpreferences gps_studio_catalog
         gps_studio_agents_audit gps_studio_projecttarget gps_vocabulary_notice gps_vocabulary_buildinfo gps_vocabulary_canvas_canvasmetrics
         gps_vocabulary_canvas_elementview gps_vocabulary_canvas_elementedit gps_vocabulary_canvas_layout gps_vocabulary_settings gps_studio_documenttiming
         gps_vocabulary_supportreport gps_vocabulary_contract gps_vocabulary_apppaths gps_studio_pluginpaths gps_studio_helperclient
         gps_vocabulary_files_projectfile gps_vocabulary_files_versionhistory gps_vocabulary_files_saveresult gps_vocabulary_files_savetarget gps_vocabulary_components_componentprovider
         gps_studio_environment gps_studio_templates
         gps_studio_plugins gps_vocabulary_components_pluginspec gps_studio_plugins_scaffold
         gps_studio_plugins_toolchain gps_studio_export gps_studio_export_modulename
         gps_studio_documents gps_studio_documents_document
         gps_studio_documents_backup gps_studio_backups gps_studio_agents
         gps_studio_mcptool gps_studio_agents_clients
         gps_studio_environment_startup)
add_library(GstPipeStudio::Application ALIAS gps_application)
