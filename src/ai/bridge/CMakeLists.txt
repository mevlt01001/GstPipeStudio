find_package(Threads REQUIRED)
gps_module(ai.bridge SOURCES bridge.cc guest.cc host.cc DEPS json os.files)
gps_test(ai.bridge bridge_test tests/bridge_test.cc LIBS Threads::Threads)
