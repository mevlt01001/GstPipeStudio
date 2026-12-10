gps_module(engine.verdict SOURCES verdict.cpp DEPS engine.api engine.policy gst.pipeline model.padkey)
gps_test(engine.verdict verdict_test tests/verdict_test.cpp)
