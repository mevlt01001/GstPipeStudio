gps_module(model.stock SOURCES stock.cc DEPS model.catalog model.everyday model.factoryfilter model.kind search)
gps_test(model.stock stock_test tests/stock_test.cc)
