gps_module(os.toolchain SOURCES toolchain.cpp DEPS os.files os.process)
gps_test(os.toolchain toolchain_test tests/toolchain_test.cpp)
