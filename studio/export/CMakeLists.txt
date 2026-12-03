# Exporting a pipeline as a standalone shared library: its name rules (modulename, which the window checks too), the
# generated source (source/ with its four parts), what ships beside it (docs) and its build (build).
add_subdirectory(cescape)
add_subdirectory(boundaryports)
add_subdirectory(modulename)

gps_component(gps_studio_export QT DEPS gps_studio_pipelineexport gps_studio_export_boundaryports gps_studio_export_modulename gps_pipeline_conf gps_pipeline_graph Qt6::Gui Qt6::Network PARTS source docs build)
