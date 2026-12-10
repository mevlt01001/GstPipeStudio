gps_module(gst.parse SOURCES parse.cpp DEPS doc.launchtext gst.base gst.value model.graph model.padkey model.plan)
gps_test(gst.parse parse_test tests/parse_test.cpp)
target_link_libraries(parse_test PRIVATE PkgConfig::GST)
