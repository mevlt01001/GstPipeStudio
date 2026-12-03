# What is installed besides the programs: the menu entry, the icons, the licence, and the links in bin/.
install(FILES gstpipestudio.desktop DESTINATION share/applications)
install(DIRECTORY icons/hicolor DESTINATION share/icons)
install(FILES ${GPS_ROOT}/LICENSE DESTINATION share/doc/gstpipestudio RENAME copyright)
# The vendored libraries the GUI is built with, each with its own licence text.
install(FILES ${GPS_ROOT}/external/quickjs/LICENSE DESTINATION share/doc/gstpipestudio RENAME LICENSE.quickjs)
install(FILES ${GPS_ROOT}/external/elkjs/LICENSE.md DESTINATION share/doc/gstpipestudio RENAME LICENSE.elkjs)
install(DIRECTORY ${GPS_ROOT}/agent_plugin/gstpipestudio DESTINATION ${GPS_PRIVATE_DIR}/agent_plugin)

# The programs are in GPS_PRIVATE_DIR/bin; bin/ gets a symlink to each so they are on PATH.
foreach(tool gstpipestudio gps-inspect gps-update gps-run gps-monitor gps-import gps-mcp)
    install(CODE "
        file(MAKE_DIRECTORY \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/bin\")
        file(CREATE_LINK ../${GPS_PRIVATE_DIR}/bin/${tool} \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/bin/${tool}\" SYMBOLIC)
    ")
endforeach()
