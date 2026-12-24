gps_module(doc.lookup SOURCES lookup.cc DEPS model.graph search)
gps_test(doc.lookup lookup_test tests/lookup_test.cc DEPS model.graph)
