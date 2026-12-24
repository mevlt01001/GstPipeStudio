gps_module(os.lock SOURCES lock.cc)
gps_test(os.lock lock_test tests/lock_test.cc DEPS os.files)
