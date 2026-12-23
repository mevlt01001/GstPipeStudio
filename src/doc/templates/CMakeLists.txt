gps_module(doc.templates SOURCES templates.cc DEPS doc.conffile doc.versions gst.value model.graph model.padkey os.files)
gps_test(doc.templates templates_test tests/templates_test.cc DEPS doc.versions LIBS PkgConfig::GST)
