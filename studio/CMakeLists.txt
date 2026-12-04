# The studio: headless application logic (documents, catalog, templates, plugins, export, MCP). Qt Core/Gui/Network,
# no widgets, no GStreamer (docs/architecture/modules.md).
if(TARGET gps_application)
    return()
endif()

find_package(Qt6 REQUIRED COMPONENTS Gui Network)
set(CMAKE_AUTOMOC ON)

add_subdirectory(apppaths)
add_subdirectory(buildinfo)
add_subdirectory(notice)
add_subdirectory(contract)
add_subdirectory(supportreport)
add_subdirectory(layout)
add_subdirectory(settings)
add_subdirectory(savetarget)
add_subdirectory(componentcatalog)
add_subdirectory(componentdocuments)
add_subdirectory(componentlibrary)
add_subdirectory(componentprovider)
add_subdirectory(pluginspec)
add_subdirectory(pluginstore)
add_subdirectory(pluginpaths)
add_subdirectory(pipelineexport)
add_subdirectory(elementcatalog)
add_subdirectory(canvasmetrics)
add_subdirectory(boxplacement)
add_subdirectory(helperclient)
add_subdirectory(documenttiming)
add_subdirectory(backupstore)
add_subdirectory(templatestore)
add_subdirectory(mcptool)
add_subdirectory(projects)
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
gps_component(gps_studio QT DEPS gps_pipeline_runtime gps_studio_apppaths gps_studio_settings gps_studio_documents gps_studio_agents gps_studio_export gps_studio_diagnosticlog gps_studio_savetarget_saveresult gps_studio_projects_projectfile gps_studio_projects_versionhistory gps_studio_savetarget gps_studio_projecttarget gps_studio_backups gps_studio_componentcatalog gps_studio_componentdocuments gps_studio_componentlibrary gps_studio_componentprovider gps_studio_templates gps_studio_plugins gps_studio_helperclient gps_studio_catalog gps_studio_documenttiming gps_studio_environment gps_studio_viewpreferences Qt6::Gui Qt6::Network)

gps_node(gps_application gps_studio gps_studio_diagnosticlog gps_studio_viewpreferences gps_studio_catalog
         gps_studio_agents_audit gps_studio_projecttarget gps_studio_notice gps_studio_buildinfo gps_studio_canvasmetrics
         gps_studio_documents_document_elementview gps_studio_documents_document_elementedit gps_studio_layout gps_studio_settings gps_studio_documenttiming
         gps_studio_supportreport gps_studio_contract gps_studio_apppaths gps_studio_pluginpaths gps_studio_helperclient
         gps_studio_projects_projectfile gps_studio_projects_versionhistory gps_studio_savetarget_saveresult gps_studio_savetarget gps_studio_componentcatalog gps_studio_componentdocuments gps_studio_componentlibrary gps_studio_componentprovider
         gps_studio_environment gps_studio_templates
         gps_studio_plugins gps_studio_pluginspec gps_studio_plugins_scaffold
         gps_studio_plugins_toolchain gps_studio_export gps_studio_export_modulename
         gps_studio_documents gps_studio_documents_document
         gps_studio_documents_backup gps_studio_backups gps_studio_agents
         gps_studio_mcptool gps_studio_agents_clients
         gps_studio_environment_startup)
add_library(GstPipeStudio::Application ALIAS gps_application)
