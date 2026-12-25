gps_module(gst.parse SOURCES parse.cc DEPS doc.launchsyntax doc.launchtext gst.base gst.registry gst.standin gst.unseen gst.value model.caps model.catalog model.graph model.padkey model.plan os.packages)
gps_test(gst.parse parse_test tests/parse_test.cc DEPS os.files LIBS PkgConfig::GST)
gps_test(gst.parse bothways_test tests/bothways_test.cc DEPS doc.importing doc.planning LIBS PkgConfig::GST)
