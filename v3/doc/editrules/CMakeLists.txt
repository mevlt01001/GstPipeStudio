gps_module(doc.editrules SOURCES editrules.cpp DEPS doc.templates engine.api model.caps model.catalog model.graph model.padkey)
gps_test(doc.editrules editrules_test tests/editrules_test.cpp)
