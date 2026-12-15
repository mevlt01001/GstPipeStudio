gps_module(engine.verdict SOURCES verdict.cc DEPS engine.api engine.policy gst.pipeline model.padkey)
gps_test(engine.verdict verdict_test tests/verdict_test.cc)
