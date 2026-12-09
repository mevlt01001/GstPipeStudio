gps_module(gst.registry SOURCES registry.cpp DEPS gst.base gst.value model.caps model.catalog nvidia.badge)
gps_test(gst.registry registry_test tests/registry_test.cpp)
target_link_libraries(registry_test PRIVATE PkgConfig::GST)
