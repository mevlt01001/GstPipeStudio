gps_module(doc.problems SOURCES problems.cc DEPS doc.session engine.api model.capswords model.padkey)
gps_test(doc.problems problems_test tests/problems_test.cc)
