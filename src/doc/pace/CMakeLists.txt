gps_module(doc.pace SOURCES pace.cc DEPS doc.trend)
gps_test(doc.pace pace_test tests/pace_test.cc DEPS engine.api)
