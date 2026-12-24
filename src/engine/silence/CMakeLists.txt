gps_module(engine.silence SOURCES silence.cc DEPS engine.policy gst.pipeline model.catalog model.plan os.clock)
gps_test(engine.silence silence_test tests/silence_test.cc DEPS model.padkey)
