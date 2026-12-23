gps_module(gst.pretend SOURCES pretend.cc LIBS PkgConfig::GST PkgConfig::GST_VIDEO)
gps_test(gst.pretend pretend_test tests/pretend_test.cc)
