gps_module(forge.store SOURCES store.cpp DEPS forge.spec json os.files)
gps_test(forge.store store_test tests/store_test.cpp)
