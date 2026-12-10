find_package(Threads REQUIRED)
gps_module(ai.transport SOURCES transport.cpp DEPS json LIBS Threads::Threads)
gps_test(ai.transport transport_test tests/transport_test.cpp)
