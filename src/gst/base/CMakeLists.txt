gps_module(gst.base SOURCES gst.cc LIBS PkgConfig::GST)
gps_test(gst.base scan_test tests/scan_test.cc DEPS os.files ENV GPS_TEST_PLUGINS=${CMAKE_BINARY_DIR}/testing)
add_dependencies(scan_test gpstestsound)
