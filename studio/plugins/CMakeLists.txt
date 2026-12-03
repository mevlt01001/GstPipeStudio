# Custom element plugins: their specification (base/spec), the sources made from it, building and loading them; the
# node's own code is the plugin library, a component provider of the canvas.
add_subdirectory(scaffold)
add_subdirectory(toolchain)

gps_component(gps_studio_plugins QT DEPS gps_lib_pluginstore gps_lib_contract gps_lib_componentprovider gps_lib_pluginpaths gps_studio_plugins_scaffold gps_lib_pluginspec gps_studio_plugins_toolchain Qt6::Gui Qt6::Network)
