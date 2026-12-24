gps_module(engine.explain SOURCES explain.cc DEPS engine.api engine.policy model.padkey model.plan)
gps_test(engine.explain explain_test tests/explain_test.cc)
gps_test(engine.explain explain_real_test tests/explain_real_test.cc DEPS engine.local gst.base)
