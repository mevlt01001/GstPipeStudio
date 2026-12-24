gps_module(gst.parse SOURCES parse.cc DEPS doc.launchtext gst.base gst.registry gst.standin gst.unseen gst.value model.graph model.padkey model.plan os.packages)
gps_test(gst.parse parse_test tests/parse_test.cc LIBS PkgConfig::GST)
