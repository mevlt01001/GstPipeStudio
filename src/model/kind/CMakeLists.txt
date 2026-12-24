gps_module(model.kind SOURCES kind.cc DEPS model.catalog)
gps_test(model.kind kind_test tests/kind_test.cc)
