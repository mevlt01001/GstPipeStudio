gps_module(wire SOURCES wire.cc DEPS json engine.api model.caps model.catalog model.graph model.padkey model.plan os.packages)
gps_test(wire wire_test tests/wire_test.cc)
