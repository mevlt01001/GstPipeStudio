gps_module(doc.view SOURCES view.cc DEPS doc.diagram doc.session doc.library doc.editrules
               doc.templates engine.api model.graph model.catalog model.kind model.padkey)
gps_test(doc.view view_test tests/view_test.cc DEPS doc.diagram doc.session doc.library
         engine.api model.graph model.catalog model.kind model.padkey model.plan os.files)
