gps_module(ai.clients SOURCES clients.cpp DEPS json os.files os.process)
gps_test(ai.clients clients_test tests/clients_test.cpp)
