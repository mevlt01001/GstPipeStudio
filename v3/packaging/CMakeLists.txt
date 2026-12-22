# What the .deb to try the studio holds (v3/scripts/make_deb.sh): the window, every command line program, what they need beside
# them, and the Qt it was built with; all under names of its own (…-v3), so it installs beside v2's package. Component "studio"
# only: the SDKs' own install rules stay out of it.
set(private lib/gstpipestudio-v3)
set(programs gstpipestudio gps-doc gps-doctor gps-element gps-import gps-inspect gps-mcp gps-monitor gps-project gps-run gps-ship
             gps-update)  # on PATH; make_deb.sh builds the target gps_studio
add_custom_target(gps_studio DEPENDS ${programs} gps-engine-worker gstgpsconf)
install(TARGETS ${programs} gps-engine-worker RUNTIME DESTINATION ${private}/bin COMPONENT studio)
# Not where GStreamer looks by itself: v2's plugin of this name is there. GST_PLUGIN_PATH shows it.
install(TARGETS gstgpsconf LIBRARY DESTINATION ${private}/gstreamer-1.0 COMPONENT studio)
# The package kit (ship.module), beside bin: where os::places looks for it. Export compiles with it.
install(DIRECTORY ${CMAKE_BINARY_DIR}/kit/ DESTINATION ${private}/kit COMPONENT studio)

install(DIRECTORY ${GPS_REPO_ROOT}/agent_plugin/gstpipestudio DESTINATION ${private}/agent_plugin COMPONENT studio)

# Qt: its libraries and plugins (xcb for a window), found through the RPATH and a qt.conf beside the program.
get_filename_component(qt "${Qt6_DIR}/../../.." ABSOLUTE)
install(DIRECTORY ${qt}/lib/ DESTINATION ${private}/lib COMPONENT studio FILES_MATCHING PATTERN "libQt6*.so.*"
        PATTERN cmake EXCLUDE PATTERN pkgconfig EXCLUDE PATTERN metatypes EXCLUDE PATTERN "objects-*" EXCLUDE)
install(DIRECTORY ${qt}/plugins/ DESTINATION ${private}/plugins COMPONENT studio
        PATTERN sqldrivers EXCLUDE PATTERN egldeviceintegrations EXCLUDE)
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/qt.conf "[Paths]\nPrefix = ..\nPlugins = plugins\nLibraries = lib\n")
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/qt.conf DESTINATION ${private}/bin COMPONENT studio)
set_target_properties(gstpipestudio PROPERTIES INSTALL_RPATH "$ORIGIN/../lib")
set_property(TARGET gstpipestudio APPEND PROPERTY LINK_OPTIONS LINKER:--disable-new-dtags)  # RPATH: Qt's own too

# On PATH, in the menu, with v2's icons under this package's name.
foreach(program IN LISTS programs)
    install(CODE "file(MAKE_DIRECTORY \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/bin\")
                  file(CREATE_LINK ../${private}/bin/${program} \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/bin/${program}-v3\" SYMBOLIC)"
            COMPONENT studio)
endforeach()
install(FILES gstpipestudio-v3.desktop DESTINATION share/applications COMPONENT studio)
foreach(size 16x16 24x24 32x32 48x48 64x64 128x128 256x256 512x512)
    install(FILES ${GPS_REPO_ROOT}/packaging/icons/hicolor/${size}/apps/gstpipestudio.png
            DESTINATION share/icons/hicolor/${size}/apps RENAME gstpipestudio-v3.png COMPONENT studio)
endforeach()
install(FILES ${GPS_REPO_ROOT}/packaging/icons/hicolor/scalable/apps/gstpipestudio.svg
        DESTINATION share/icons/hicolor/scalable/apps RENAME gstpipestudio-v3.svg COMPONENT studio)
install(FILES ${GPS_REPO_ROOT}/LICENSE DESTINATION share/doc/gstpipestudio-v3 RENAME copyright COMPONENT studio)
