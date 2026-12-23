# What the .deb holds (scripts/make_deb.sh): the window, the command line programs, what they need beside them, and the
# Qt it was built with. Component "studio" only: the SDKs' own install rules stay out of it.
set(private lib/gstpipestudio)
set(programs gstpipestudio gps-check gps-doctor gps-edit gps-element gps-import gps-inspect gps-mcp gps-monitor gps-project
             gps-run gps-ship)  # on PATH; make_deb.sh builds the target gps_studio
add_custom_target(gps_studio DEPENDS ${programs} gps-engine-worker gstgpsconf)
install(TARGETS ${programs} gps-engine-worker RUNTIME DESTINATION ${private}/bin COMPONENT studio)
# Where GStreamer looks by itself: gst-launch-1.0 knows the .conf files of GPS_PIPELINE_PATH.
install(TARGETS gstgpsconf LIBRARY DESTINATION lib/${CMAKE_LIBRARY_ARCHITECTURE}/gstreamer-1.0 COMPONENT studio)
# The package kit (ship.module), beside bin: where os::places looks for it. Export compiles with it.
install(DIRECTORY ${CMAKE_BINARY_DIR}/kit/ DESTINATION ${private}/kit COMPONENT studio)
install(DIRECTORY ${GPS_REPO_ROOT}/agent_plugin/gstpipestudio DESTINATION ${private}/agent_plugin COMPONENT studio)

# Qt: its libraries and plugins (xcb and Wayland for a window), found through the RPATH and a qt.conf beside the program.
get_filename_component(qt "${Qt6_DIR}/../../.." ABSOLUTE)
install(DIRECTORY ${qt}/lib/ DESTINATION ${private}/lib COMPONENT studio FILES_MATCHING PATTERN "libQt6*.so.*"
        PATTERN cmake EXCLUDE PATTERN pkgconfig EXCLUDE PATTERN metatypes EXCLUDE PATTERN "objects-*" EXCLUDE)
install(DIRECTORY ${qt}/plugins/ DESTINATION ${private}/plugins COMPONENT studio
        PATTERN sqldrivers EXCLUDE PATTERN egldeviceintegrations EXCLUDE)
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/qt.conf "[Paths]\nPrefix = ..\nPlugins = plugins\nLibraries = lib\n")
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/qt.conf DESTINATION ${private}/bin COMPONENT studio)
set_target_properties(gstpipestudio PROPERTIES INSTALL_RPATH "$ORIGIN/../lib")
set_property(TARGET gstpipestudio APPEND PROPERTY LINK_OPTIONS LINKER:--disable-new-dtags)  # RPATH: Qt's own too

# On PATH and in the menu.
foreach(program IN LISTS programs)
    install(CODE "file(MAKE_DIRECTORY \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/bin\")
                  file(CREATE_LINK ../${private}/bin/${program} \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/bin/${program}\" SYMBOLIC)"
            COMPONENT studio)
endforeach()
install(FILES gstpipestudio.desktop DESTINATION share/applications COMPONENT studio)
install(DIRECTORY icons/hicolor DESTINATION share/icons COMPONENT studio)
install(FILES ${GPS_REPO_ROOT}/LICENSE DESTINATION share/doc/gstpipestudio RENAME copyright COMPONENT studio)
