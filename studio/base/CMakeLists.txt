# The studio's base: what its parts share and build on, in dependency order (messages and the log, the Qt names of the
# contract, paths and settings, the canvas layout, the helper programs' client and catalog, files and what can be
# placed on a canvas).
add_subdirectory(notice)
add_subdirectory(diagnosticlog)
add_subdirectory(buildinfo)
add_subdirectory(canvasmetrics)
add_subdirectory(elementview)
add_subdirectory(elementedit)
add_subdirectory(layout)
add_subdirectory(settings)
add_subdirectory(viewpreferences)
add_subdirectory(factorycatalog)
add_subdirectory(documenttiming)
add_subdirectory(supportreport)
add_subdirectory(mcpaudit)
add_subdirectory(saveresult)
add_subdirectory(versionhistory)
add_subdirectory(projectfile)
add_subdirectory(savetarget)
add_subdirectory(projecttarget)
add_subdirectory(componentprovider)

gps_node(gps_studio_base gps_studio_base_notice gps_studio_base_diagnosticlog gps_studio_base_buildinfo gps_studio_base_canvasmetrics gps_studio_base_elementview gps_studio_base_elementedit gps_studio_base_layout gps_studio_base_settings gps_studio_base_viewpreferences gps_studio_base_factorycatalog gps_studio_base_documenttiming gps_studio_base_supportreport gps_studio_base_mcpaudit gps_studio_base_saveresult gps_studio_base_versionhistory gps_studio_base_projectfile gps_studio_base_savetarget gps_studio_base_projecttarget gps_studio_base_componentprovider)
