# Exporting a pipeline as a standalone shared library: its name rules (modulename, which the window checks too), the
# generated source (source/ with its four parts), what ships beside it (docs) and its build (build).
add_subdirectory(base)
add_subdirectory(modulename)

gps_component(gps_studio_export QT DEPS gps_studio_export_base_ports gps_studio_export_modulename gps_studio_export_base_contracts gps_studio_plugins gps_base_conf gps_base_graph Qt6::Gui Qt6::Network PARTS source docs build)
