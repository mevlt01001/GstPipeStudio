gps_module(model.history SOURCES history.cc DEPS model.graph)
gps_test(model.history history_test tests/history_test.cc)
