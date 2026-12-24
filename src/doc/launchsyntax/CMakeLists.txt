gps_module(doc.launchsyntax SOURCES read.cc pads.cc write.cc DEPS model.caps model.catalog model.graph model.padkey model.plan utf8)
gps_test(doc.launchsyntax launchsyntax_test tests/launchsyntax_test.cc)
