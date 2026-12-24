gps_module(doc.answer SOURCES answer.cc DEPS doc.trend engine.api engine.explain model.capswords model.padkey model.plan os.clock)
gps_test(doc.answer answer_test tests/answer_test.cc)
