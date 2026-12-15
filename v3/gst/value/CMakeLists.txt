gps_module(gst.value SOURCES value.cpp DEPS gst.base model.caps model.catalog model.padkey LIBS PkgConfig::GST)
gps_test(gst.value value_test tests/value_test.cpp)
