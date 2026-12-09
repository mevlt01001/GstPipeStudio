gps_module(wire SOURCES wire.cpp DEPS json engine.api model.caps model.catalog model.padkey)
gps_test(wire wire_test tests/wire_test.cpp)
