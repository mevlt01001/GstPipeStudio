gps_module(gst.registry SOURCES registry.cc DEPS gst.base gst.value model.caps model.catalog nvidia.badge os.packages)
gps_test(gst.registry registry_test tests/registry_test.cc DEPS model.padkey LIBS PkgConfig::GST)
