gps_module(gst.base SOURCES gst.cpp LIBS PkgConfig::GST)
gps_test(gst.base scan_test tests/scan_test.cpp ENV GPS_TEST_PLUGINS=${CMAKE_BINARY_DIR}/testing)
add_dependencies(scan_test gpstestsound)
