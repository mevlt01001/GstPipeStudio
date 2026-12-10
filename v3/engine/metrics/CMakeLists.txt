gps_module(engine.metrics SOURCES metrics.cpp DEPS engine.api model.meter)
gps_test(engine.metrics metrics_test tests/metrics_test.cpp)
