gps_module(doc.mending SOURCES mending.cc DEPS doc.editrules doc.problems doc.remedy doc.session engine.api model.graph model.padkey)
gps_test(doc.mending mending_test tests/mending_test.cc DEPS model.plan)
