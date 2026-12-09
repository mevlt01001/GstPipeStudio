gps_module(doc.templates SOURCES templates.cpp DEPS doc.conffile gst.value model.graph model.padkey os.files)
gps_test(doc.templates templates_test tests/templates_test.cpp)
target_link_libraries(templates_test PRIVATE PkgConfig::GST)
