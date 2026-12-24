gps_module(gst.standin SOURCES standin.cc DEPS gst.base os.files LIBS PkgConfig::GST)
gps_test(gst.standin standin_test tests/standin_test.cc)
