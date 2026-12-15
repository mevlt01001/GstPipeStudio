gps_module(forge.store SOURCES store.cc DEPS forge.spec json os.files)
gps_test(forge.store store_test tests/store_test.cc)
