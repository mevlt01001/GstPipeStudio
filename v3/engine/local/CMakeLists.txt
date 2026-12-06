gps_module(engine.local SOURCES local.cpp DEPS engine.api engine.policy gst.pipeline model.plan model.padkey)
gps_test(engine.local local_test tests/local_test.cpp)
target_link_libraries(local_test PRIVATE PkgConfig::GST)
