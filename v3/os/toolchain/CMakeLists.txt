gps_module(os.toolchain SOURCES toolchain.cc DEPS json os.files os.process)
gps_test(os.toolchain toolchain_test tests/toolchain_test.cc)
