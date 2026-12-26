# What the .deb holds (scripts/make_deb.sh): the window, the command line programs, what they need beside them, and the
# part of Qt the window uses. Component "studio" only: the SDKs' own install rules stay out of it.
set(private lib/gstpipestudio)
set(shared share/gstpipestudio)
set(programs gstpipestudio gps-check gps-doctor gps-edit gps-element gps-import gps-inspect gps-mcp gps-monitor gps-project
             gps-run gps-ship)  # on PATH; make_deb.sh builds the target gps_studio
add_custom_target(gps_studio DEPENDS ${programs} gps-engine-worker gstgpsconf gps_runtime_sdk)
install(TARGETS ${programs} gps-engine-worker RUNTIME DESTINATION ${private}/bin COMPONENT studio)
# Where GStreamer looks by itself: gst-launch-1.0 knows the .conf files of GPS_PIPELINE_PATH.
install(TARGETS gstgpsconf LIBRARY DESTINATION lib/${CMAKE_LIBRARY_ARCHITECTURE}/gstreamer-1.0 COMPONENT studio)
# The package kit (ship.module), beside bin: where os::places looks for it. Export compiles with it.
install(DIRECTORY ${CMAKE_BINARY_DIR}/kit/ DESTINATION ${private}/kit COMPONENT studio)
install(DIRECTORY ${GPS_REPO_ROOT}/agent_plugin/gstpipestudio DESTINATION ${private}/agent_plugin COMPONENT studio)

# Qt: exactly what the window uses, whatever else the Qt it is built with has. A plugin is found at run time, so nothing
# but this list says that it is needed: X11 (on Wayland too, through Xwayland), the desktop's own file dialog and its
# light or dark, and typing letters that take several keys. No GTK theme: it would bring all of GTK into Depends.
# scripts/make_deb.sh checks that nothing is missing; packaging/copyright names Qt's version.
get_filename_component(qt "${Qt6_DIR}/../../.." ABSOLUTE)
foreach(library Core DBus Gui Widgets XcbQpa)
    install(DIRECTORY ${qt}/lib/ DESTINATION ${private}/lib COMPONENT studio FILES_MATCHING PATTERN "libQt6${library}.so.*"
            PATTERN cmake EXCLUDE PATTERN pkgconfig EXCLUDE PATTERN metatypes EXCLUDE PATTERN "objects-*" EXCLUDE)
endforeach()
foreach(plugin platforms/libqxcb platformthemes/libqxdgdesktopportal platforminputcontexts/libcomposeplatforminputcontextplugin
               platforminputcontexts/libibusplatforminputcontextplugin)
    get_filename_component(folder ${plugin} DIRECTORY)
    install(PROGRAMS ${qt}/plugins/${plugin}.so DESTINATION ${private}/plugins/${folder} COMPONENT studio)
endforeach()
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/qt.conf "[Paths]\nPrefix = ..\nPlugins = plugins\nLibraries = lib\n")
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/qt.conf DESTINATION ${private}/bin COMPONENT studio)
set_target_properties(gstpipestudio PROPERTIES INSTALL_RPATH "$ORIGIN/../lib")
set_property(TARGET gstpipestudio APPEND PROPERTY LINK_OPTIONS LINKER:--disable-new-dtags)  # RPATH: Qt's own too

# The examples and the licences: in share, and beside bin, where os::places looks for them.
install(DIRECTORY ${CMAKE_BINARY_DIR}/examples ${CMAKE_BINARY_DIR}/licenses DESTINATION ${shared} COMPONENT studio)

# In the menu, by a double click on a pipeline, in the software centre.
install(FILES gstpipestudio.desktop DESTINATION share/applications COMPONENT studio)
install(FILES gstpipestudio.xml DESTINATION share/mime/packages COMPONENT studio)
install(FILES io.github.mevlt01001.GstPipeStudio.metainfo.xml DESTINATION share/metainfo COMPONENT studio)
install(DIRECTORY icons/hicolor DESTINATION share/icons COMPONENT studio)
install(FILES copyright DESTINATION share/doc/gstpipestudio COMPONENT studio)

# gps_link(<path> <what it leads to>): a link, both under the prefix.
function(gps_link path target)
    get_filename_component(folder ${path} DIRECTORY)
    install(CODE "file(MAKE_DIRECTORY \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/${folder}\")
                  file(CREATE_LINK ${target} \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/${path}\" SYMBOLIC)" COMPONENT studio)
endfunction()
foreach(program IN LISTS programs)
    gps_link(bin/${program} ../${private}/bin/${program})
endforeach()
gps_link(${private}/examples ../../${shared}/examples)
gps_link(${private}/licenses ../../${shared}/licenses)
