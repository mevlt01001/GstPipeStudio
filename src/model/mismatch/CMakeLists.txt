gps_module(model.mismatch SOURCES mismatch.cc DEPS model.caps model.capswords)
gps_test(model.mismatch mismatch_test tests/mismatch_test.cc)
