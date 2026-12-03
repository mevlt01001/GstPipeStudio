# What the native backend's parts build on, in dependency order: the Protocol Classes, the GStreamer versions, the
# names of native pads, the element registry, making one element, building a Graph into a GstBin.
add_subdirectory(contracts)
add_subdirectory(compat)
add_subdirectory(padnames)
add_subdirectory(inspect)
add_subdirectory(elementmaker)
add_subdirectory(build)

gps_node(gps_studio_gstreamer_native_base gps_studio_gstreamer_native_base_contracts gps_studio_gstreamer_native_base_compat gps_studio_gstreamer_native_base_padnames gps_studio_gstreamer_native_base_inspect gps_studio_gstreamer_native_base_elementmaker gps_studio_gstreamer_native_base_build)
