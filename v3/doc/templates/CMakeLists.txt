gps_module(doc.templates SOURCES templates.cc DEPS doc.conffile gst.value model.graph model.padkey os.files)
gps_test(doc.templates templates_test tests/templates_test.cc LIBS PkgConfig::GST)
