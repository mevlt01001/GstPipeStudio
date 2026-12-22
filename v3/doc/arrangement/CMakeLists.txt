gps_module(doc.arrangement SOURCES arrangement.cc DEPS doc.diagram layoutengine model.graph)
gps_test(doc.arrangement arrangement_test tests/arrangement_test.cc DEPS doc.diagram layoutengine model.graph)
