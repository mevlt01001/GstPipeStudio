# Custom element plugins: their specification (base/spec), the sources made from it, building and loading them; the
# node's own code is the plugin library, a component provider of the canvas.
add_subdirectory(scaffold)
add_subdirectory(toolchain)

gps_component(gps_studio_plugins QT DEPS gps_studio_pluginstore gps_vocabulary_contract gps_vocabulary_components_componentprovider gps_studio_pluginpaths gps_studio_plugins_scaffold gps_vocabulary_components_pluginspec gps_studio_plugins_toolchain Qt6::Gui Qt6::Network)
