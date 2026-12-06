gps_module(doc.conffile SOURCES conffile.cpp DEPS model.padkey model.graph)
gps_test(doc.conffile conffile_test tests/conffile_test.cpp)
target_compile_definitions(conffile_test PRIVATE GPS_REPO_ROOT="${GPS_REPO_ROOT}")
