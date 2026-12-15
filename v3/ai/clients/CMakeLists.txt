gps_module(ai.clients SOURCES clients.cc DEPS json os.files os.process)
gps_test(ai.clients clients_test tests/clients_test.cc)
