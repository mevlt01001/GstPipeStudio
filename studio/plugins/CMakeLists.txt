# Custom element plugins: their specification (base/spec), the sources made from it, building and loading them; the
# node's own code is the plugin library, a component provider of the canvas.
add_subdirectory(scaffold)
add_subdirectory(toolchain)

gps_component(gps_studio_plugins QT DEPS gps_lib_contract gps_studio_base_componentprovider gps_lib_pluginpaths gps_studio_plugins_scaffold gps_lib_pluginspec gps_studio_plugins_toolchain gps_studio_base_factorycatalog Qt6::Gui Qt6::Network)
