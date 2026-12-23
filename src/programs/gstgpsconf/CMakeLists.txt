gps_plugin(programs.gstgpsconf gstgpsconf SOURCES plugin.cc DEPS doc.conffile doc.planning gst.pipeline model.plan os.files)

gps_script_test(programs.gstgpsconf plugin_test TIMEOUT 300 ARGS ${CMAKE_BINARY_DIR}/plugins ${GPS_FIXTURES})
gps_script_test(programs.gstgpsconf ghost_test ARGS ${CMAKE_BINARY_DIR}/plugins ${GPS_FIXTURES})
